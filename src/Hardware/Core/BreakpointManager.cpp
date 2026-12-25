#include "Hardware/Core/BreakpointManager.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"

namespace Hardware {

BreakpointManager::BreakpointManager() = default;
BreakpointManager::~BreakpointManager() = default;

uint32_t BreakpointManager::AddBreakpoint(Breakpoint breakpoint) {
    std::scoped_lock lock(bpMutex);
    breakpoint.id = nextId++;
    for (auto& cond : breakpoint.conditions) {
        if (cond.type == BreakpointType::Expression && cond.ast == nullptr && !cond.expression.empty()) {
            cond.ast = BreakpointConditionEvaluator::ParseExpression(cond.expression);
        }
        if (cond.type == BreakpointType::Expression && !cond.compiledExpr.has_value() && cond.ast != nullptr) {
            cond.compiledExpr = BreakpointConditionEvaluator::CompileExpression(cond.ast.get());
        }
    }
    breakpoints.push_back(std::move(breakpoint));
    UpdateFastPath();
    return breakpoints.back().id;
}

void BreakpointManager::RemoveBreakpoint(uint32_t breakpointId) {
    std::lock_guard<std::mutex> lock(bpMutex);
    const std::size_t erased =
        std::erase_if(breakpoints, [breakpointId](const Breakpoint& entry) { return entry.id == breakpointId; });
    if (erased > 0) {
        conditionEvaluator.ClearChangedValues();
    }
    UpdateFastPath();
}

void BreakpointManager::SetEnabled(uint32_t breakpointId, bool enabled) {
    std::lock_guard<std::mutex> lock(bpMutex);
    for (auto& entry : breakpoints) {
        if (entry.id == breakpointId) {
            entry.enabled = enabled;
            break;
        }
    }
    UpdateFastPath();
}

void BreakpointManager::ClearAll() {
    std::lock_guard<std::mutex> lock(bpMutex);
    breakpoints.clear();
    conditionEvaluator.ClearChangedValues();
    watchpointTriggered.store(false, std::memory_order_release);
    UpdateFastPath();
}

uint32_t BreakpointManager::Evaluate(const CPU& cpu, const Bus& bus) {
    if (!hasAnyBreakpoints.load(std::memory_order_relaxed)) {
        return 0;
    }

    const bool pcCandidate = IsPCBreakpoint(cpu.PC);
    const bool wpHit = watchpointTriggered.load(std::memory_order_acquire);
    const bool alwaysComplex = hasAlwaysComplex.load(std::memory_order_relaxed);

    if (!pcCandidate && !wpHit && !alwaysComplex) {
        return 0;
    }

    const uint16_t wpAddr = wpHit ? watchpointAddress.load(std::memory_order_relaxed) : 0;

    std::lock_guard<std::mutex> lock(bpMutex);
    if (pcCandidate) {
        for (const std::size_t idx : simplePCBreakpointIndices) {
            auto& entry = breakpoints[idx];
            if (!entry.enabled || entry.conditions.empty()) {
                continue;
            }
            if (entry.conditions.front().address != cpu.PC) {
                continue;
            }
            entry.hitCount++;
            if (entry.hitOnce) {
                entry.enabled = false;
                UpdateFastPath();
            }
            watchpointTriggered.store(false, std::memory_order_release);
            return entry.id;
        }
        for (const std::size_t idx : pcGatedComplexIndices) {
            auto& entry = breakpoints[idx];
            if (!entry.enabled || entry.conditions.empty()) {
                continue;
            }
            if (conditionEvaluator.CheckBreakpoint(entry, cpu, bus, wpHit, wpAddr)) {
                entry.hitCount++;
                if (entry.hitOnce) {
                    entry.enabled = false;
                    UpdateFastPath();
                }
                watchpointTriggered.store(false, std::memory_order_release);
                return entry.id;
            }
        }
    }

    if (wpHit) {
        for (const std::size_t idx : watchpointGatedComplexIndices) {
            auto& entry = breakpoints[idx];
            if (!entry.enabled || entry.conditions.empty()) {
                continue;
            }
            if (conditionEvaluator.CheckBreakpoint(entry, cpu, bus, wpHit, wpAddr)) {
                entry.hitCount++;
                if (entry.hitOnce) {
                    entry.enabled = false;
                    UpdateFastPath();
                }
                watchpointTriggered.store(false, std::memory_order_release);
                return entry.id;
            }
        }
    }

    if (alwaysComplex) {
        for (const std::size_t idx : alwaysComplexIndices) {
            auto& entry = breakpoints[idx];
            if (!entry.enabled || entry.conditions.empty()) {
                continue;
            }
            if (conditionEvaluator.CheckBreakpoint(entry, cpu, bus, wpHit, wpAddr)) {
                entry.hitCount++;
                if (entry.hitOnce) {
                    entry.enabled = false;
                    UpdateFastPath();
                }
                watchpointTriggered.store(false, std::memory_order_release);
                return entry.id;
            }
        }
    }

    watchpointTriggered.store(false, std::memory_order_release);
    return 0;
}

std::vector<Breakpoint> BreakpointManager::GetBreakpointsSnapshot() const {
    std::lock_guard<std::mutex> lock(bpMutex);
    return breakpoints;
}

void BreakpointManager::NotifyWrite(uint16_t address, uint8_t /*value*/) {
    if ((watchpointWriteMask[address >> 6].load(std::memory_order_relaxed) & (1ULL << (address & 63U))) == 0) {
        return;
    }
    watchpointAddress.store(address, std::memory_order_relaxed);
    watchpointTriggered.store(true, std::memory_order_release);
}

void BreakpointManager::ClearWatchpointHit() {
    watchpointTriggered.store(false, std::memory_order_release);
}

void BreakpointManager::UpdateFastPath() {
    std::array<uint64_t, 1024> nextPcMask{};
    std::array<uint64_t, 1024> nextWatchMask{};
    simplePCBreakpointIndices.clear();
    pcGatedComplexIndices.clear();
    watchpointGatedComplexIndices.clear();
    alwaysComplexIndices.clear();
    bool any = false;
    bool complex = false;
    bool watchpoints = false;
    for (std::size_t i = 0; i < breakpoints.size(); ++i) {
        const auto& breakpointEntry = breakpoints[i];
        if (!breakpointEntry.enabled) {
            continue;
        }
        any = true;
        const bool isSimplePCOnly =
            breakpointEntry.conditions.size() == 1 &&
            breakpointEntry.conditions.front().type == BreakpointType::PCAddress &&
            breakpointEntry.compoundOp == LogicOp::And;

        if (isSimplePCOnly) {
            const uint16_t addr = breakpointEntry.conditions.front().address;
            nextPcMask[addr >> 6] |= (1ULL << (addr & 63U));
            simplePCBreakpointIndices.push_back(i);
            continue;
        }

        complex = true;
        bool hasPC = false;
        bool hasWP = false;
        for (const auto& cond : breakpointEntry.conditions) {
            if (cond.type == BreakpointType::PCAddress) {
                nextPcMask[cond.address >> 6] |= (1ULL << (cond.address & 63U));
                hasPC = true;
            }
            if (cond.type == BreakpointType::MemoryWatchpoint) {
                nextWatchMask[cond.address >> 6] |= (1ULL << (cond.address & 63U));
                watchpoints = true;
                hasWP = true;
            }
        }

        if (breakpointEntry.compoundOp == LogicOp::And && hasPC) {
            pcGatedComplexIndices.push_back(i);
        } else if (breakpointEntry.compoundOp == LogicOp::And && hasWP) {
            watchpointGatedComplexIndices.push_back(i);
        } else {
            alwaysComplexIndices.push_back(i);
        }
    }
    // Publish bitmasks word-by-word to avoid a transient zeroed blanking window
    for (std::size_t i = 0; i < 1024; ++i) {
        pcBreakpointMask[i].store(nextPcMask[i], std::memory_order_release);
        watchpointWriteMask[i].store(nextWatchMask[i], std::memory_order_release);
    }
    hasAnyBreakpoints.store(any, std::memory_order_relaxed);
    hasComplexBreakpoints.store(complex, std::memory_order_relaxed);
    hasAlwaysComplex.store(!alwaysComplexIndices.empty(), std::memory_order_relaxed);
    hasWatchpoints.store(watchpoints, std::memory_order_relaxed);
    version.store(version.load(std::memory_order_relaxed) + 1, std::memory_order_release);
}

}  // namespace Hardware
