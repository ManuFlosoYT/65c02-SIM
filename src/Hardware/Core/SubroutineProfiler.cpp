#include "Hardware/Core/SubroutineProfiler.h"

#include <algorithm>
#include <format>
#include <utility>

#include "Hardware/Core/SymbolTable.h"

namespace Hardware {

std::shared_ptr<FlameGraphNode> FlameGraphNode::FindOrAddChild(uint16_t childAddr, std::string_view childName,
                                                               bool interrupt) {
    for (const auto& child : children) {
        if (child && child->address == childAddr && child->isInterrupt == interrupt) {
            if (!childName.empty() && (child->name.empty() || (child->name[0] == '$' && childName[0] != '$'))) {
                child->name.assign(childName);
            }
            return child;
        }
    }
    auto newChild = std::make_shared<FlameGraphNode>();
    newChild->address = childAddr;
    newChild->name.assign(childName);
    newChild->isInterrupt = interrupt;
    children.push_back(newChild);
    return newChild;
}

FlameGraphNode* SubroutineProfiler::FindOrCreateChild(FlameGraphNode* parent, uint16_t childAddr, bool interrupt,
                                                      std::string_view explicitName) {
    for (const auto& child : parent->children) {
        if (child && child->address == childAddr && child->isInterrupt == interrupt) {
            if (!explicitName.empty() && (child->name.empty() || (child->name[0] == '$' && explicitName[0] != '$'))) {
                child->name.assign(explicitName);
            }
            return child.get();
        }
    }
    auto newChild = std::make_shared<FlameGraphNode>();
    newChild->address = childAddr;
    newChild->name = explicitName.empty() ? ResolveName(childAddr) : std::string(explicitName);
    newChild->isInterrupt = interrupt;
    FlameGraphNode* ptr = newChild.get();
    parent->children.push_back(std::move(newChild));
    return ptr;
}

SubroutineProfiler::SubroutineProfiler() {
    root = std::make_shared<FlameGraphNode>();
    root->name = "Root";
}

void SubroutineProfiler::SetEnabled(bool isEnabled) {
    std::lock_guard<std::mutex> lock(profilerMutex);
    enabled.store(isEnabled, std::memory_order_release);
}

void SubroutineProfiler::Clear() {
    std::lock_guard<std::mutex> lock(profilerMutex);
    root = std::make_shared<FlameGraphNode>();
    root->name = "Root";
    callStackDepth = 0;
    overflowDepth.store(0, std::memory_order_relaxed);
    pageCrossTracker.ClearAlerts();
    lastCycle = 0;
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::Reset() { Clear(); }

void SubroutineProfiler::ClearPageCrossAlerts() {
    std::lock_guard<std::mutex> lock(profilerMutex);
    pageCrossTracker.ClearAlerts();
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::SetSymbolTable(const Control::SymbolTable* symTable) {
    std::lock_guard<std::mutex> lock(profilerMutex);
    const size_t symCount = symTable != nullptr ? symTable->GetSymbolCount() : 0;
    if (symTable == symbolTable && (symTable == nullptr || symCount == lastSymCount)) {
        return;
    }
    symbolTable = symTable;
    lastSymCount = symCount;
    if (symbolTable != nullptr && root != nullptr) {
        auto updateNames = [&](auto& self, const std::shared_ptr<FlameGraphNode>& node, size_t depth = 0) -> void {
            if (!node || depth > MAX_CALL_STACK_DEPTH) {
                return;
            }
            if (node->address != 0 && (node->name.empty() || node->name[0] == '$')) {
                std::string resolved = ResolveName(node->address);
                if (!resolved.empty() && resolved[0] != '$') {
                    node->name = std::move(resolved);
                }
            }
            for (const auto& child : node->children) {
                self(self, child, depth + 1);
            }
        };
        updateNames(updateNames, root);
        for (auto& alert : pageCrossTracker.GetAlerts()) {
            if (alert.subroutineAddr != 0 && (alert.subroutineName.empty() || alert.subroutineName[0] == '$')) {
                std::string resolved = ResolveName(alert.subroutineAddr);
                if (!resolved.empty() && resolved[0] != '$') {
                    alert.subroutineName = std::move(resolved);
                }
            }
        }
    }
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::OnJSR(uint16_t targetAddr, uint16_t returnAddr, uint64_t currentCycle) {
    if (!enabled.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard<std::mutex> lock(profilerMutex);
    lastCycle = std::max(lastCycle, currentCycle);

    if (callStackDepth >= MAX_CALL_STACK_DEPTH) {
        overflowDepth.store(overflowDepth.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        return;
    }

    FlameGraphNode* parent = callStackDepth == 0 ? root.get() : callStack[callStackDepth - 1].node;
    FlameGraphNode* node = FindOrCreateChild(parent, targetAddr, false);
    node->callCount++;
    callStack[callStackDepth++] = {node, currentCycle, 0, returnAddr, false};
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::OnRTS(uint64_t currentCycle) {
    if (!enabled.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard<std::mutex> lock(profilerMutex);
    lastCycle = std::max(lastCycle, currentCycle);
    const size_t overflow = overflowDepth.load(std::memory_order_relaxed);
    if (overflow > 0) {
        overflowDepth.store(overflow - 1, std::memory_order_relaxed);
        return;
    }
    PopFrame(currentCycle);
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::OnBRK(uint16_t vectorAddr, uint16_t pc, uint64_t currentCycle) {
    if (!enabled.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard<std::mutex> lock(profilerMutex);
    lastCycle = std::max(lastCycle, currentCycle);

    if (callStackDepth >= MAX_CALL_STACK_DEPTH) {
        overflowDepth.store(overflowDepth.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        return;
    }

    FlameGraphNode* parent = callStackDepth == 0 ? root.get() : callStack[callStackDepth - 1].node;
    FlameGraphNode* node = FindOrCreateChild(parent, vectorAddr, true);
    node->callCount++;
    callStack[callStackDepth++] = {node, currentCycle, 0, pc, true};
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::OnRTI(uint64_t currentCycle) {
    if (!enabled.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard<std::mutex> lock(profilerMutex);
    lastCycle = std::max(lastCycle, currentCycle);
    const size_t overflow = overflowDepth.load(std::memory_order_relaxed);
    if (overflow > 0) {
        overflowDepth.store(overflow - 1, std::memory_order_relaxed);
        return;
    }
    PopFrame(currentCycle);
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::OnInterrupt(uint16_t vectorAddr, uint64_t currentCycle, std::string_view name) {
    if (!enabled.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard<std::mutex> lock(profilerMutex);
    lastCycle = std::max(lastCycle, currentCycle);

    if (callStackDepth >= MAX_CALL_STACK_DEPTH) {
        overflowDepth.store(overflowDepth.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        return;
    }

    FlameGraphNode* parent = callStackDepth == 0 ? root.get() : callStack[callStackDepth - 1].node;
    FlameGraphNode* node = FindOrCreateChild(parent, vectorAddr, true, name);
    node->callCount++;
    callStack[callStackDepth++] = {node, currentCycle, 0, 0, true};
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::OnPageCross(uint16_t pc, uint16_t baseAddr, uint16_t effectiveAddr) {
    if (!enabled.load(std::memory_order_relaxed)) {
        return;
    }
    std::lock_guard<std::mutex> lock(profilerMutex);

    uint16_t subAddr = 0;
    std::string_view subName = "Root";
    if (callStackDepth > 0) {
        FlameGraphNode* activeNode = callStack[callStackDepth - 1].node;
        activeNode->pageCrossPenalties++;
        subAddr = activeNode->address;
        subName = activeNode->name;
    } else {
        root->pageCrossPenalties++;
    }

    pageCrossTracker.OnPageCross(pc, baseAddr, effectiveAddr, subAddr, subName);
    dataVersion.fetch_add(1, std::memory_order_release);
}

void SubroutineProfiler::PopFrame(uint64_t currentCycle) {
    if (callStackDepth == 0) {
        return;
    }
    const CallFrame frame = callStack[--callStackDepth];

    uint64_t duration = (currentCycle >= frame.startCycle) ? (currentCycle - frame.startCycle) : 0;
    frame.node->totalCycles += duration;
    uint64_t childDuration = std::min(frame.childCycles, duration);
    frame.node->selfCycles += (duration - childDuration);

    if (callStackDepth > 0) {
        callStack[callStackDepth - 1].childCycles += duration;
    }
}

SubroutineProfiler::Snapshot SubroutineProfiler::GetSnapshot() const {
    std::lock_guard<std::mutex> lock(profilerMutex);

    Snapshot snapshot;
    if (!root) {
        snapshot.root = std::make_shared<FlameGraphNode>();
        snapshot.root->name = "Root";
        return snapshot;
    }

    std::array<FlameGraphNode*, MAX_CALL_STACK_DEPTH> activeClones{};
    auto cloneTree = [&](auto& self, const std::shared_ptr<FlameGraphNode>& src, size_t depth = 0,
                         bool onActivePath = true) -> std::shared_ptr<FlameGraphNode> {
        if (!src || depth > MAX_CALL_STACK_DEPTH) {
            return nullptr;
        }
        auto dst = std::make_shared<FlameGraphNode>();
        dst->address = src->address;
        dst->name = src->name;
        if (dst->address != 0 && (dst->name.empty() || dst->name[0] == '$') && symbolTable != nullptr) {
            std::string resolved = ResolveName(dst->address);
            if (!resolved.empty() && resolved[0] != '$') {
                dst->name = std::move(resolved);
            }
        }
        dst->totalCycles = src->totalCycles;
        dst->selfCycles = src->selfCycles;
        dst->callCount = src->callCount;
        dst->pageCrossPenalties = src->pageCrossPenalties;
        dst->isInterrupt = src->isInterrupt;
        if (onActivePath && depth > 0 && depth <= callStackDepth) {
            activeClones[depth - 1] = dst.get();
        }

        dst->children.reserve(src->children.size());
        for (const auto& child : src->children) {
            const bool childOnActivePath =
                onActivePath && depth < callStackDepth && child.get() == callStack[depth].node;
            auto childClone = self(self, child, depth + 1, childOnActivePath);
            if (childClone) {
                dst->children.push_back(std::move(childClone));
            }
        }
        return dst;
    };

    snapshot.root = cloneTree(cloneTree, root);

    uint64_t currentCycle = lastCycle;
    uint64_t activeChildElapsed = 0;
    for (size_t i = callStackDepth; i > 0; --i) {
        const auto& frame = callStack[i - 1];
        FlameGraphNode* clonedNode = activeClones[i - 1];
        if (clonedNode != nullptr && currentCycle >= frame.startCycle) {
            uint64_t elapsed = currentCycle - frame.startCycle;
            uint64_t childDuration = frame.childCycles + activeChildElapsed;
            uint64_t selfElapsed = (elapsed > childDuration) ? (elapsed - childDuration) : 0;
            clonedNode->totalCycles += elapsed;
            clonedNode->selfCycles += selfElapsed;
            activeChildElapsed = elapsed;
        }
    }

    uint64_t sumChildren = 0;
    for (const auto& child : snapshot.root->children) {
        if (child) {
            sumChildren += child->totalCycles;
        }
    }
    snapshot.root->totalCycles = sumChildren;
    snapshot.totalCycles = sumChildren;

    snapshot.pageCrossAlerts = pageCrossTracker.GetAlerts();
    if (symbolTable != nullptr) {
        for (auto& alert : snapshot.pageCrossAlerts) {
            if (alert.subroutineAddr != 0 && (alert.subroutineName.empty() || alert.subroutineName[0] == '$')) {
                std::string resolved = ResolveName(alert.subroutineAddr);
                if (!resolved.empty() && resolved[0] != '$') {
                    alert.subroutineName = std::move(resolved);
                }
            }
        }
    }
    return snapshot;
}

std::string SubroutineProfiler::ResolveName(uint16_t addr) const {
    if (symbolTable != nullptr) {
        const auto* sym = symbolTable->GetSymbolAtAddress(addr);
        if (sym != nullptr && !sym->name.empty()) {
            return sym->name;
        }
    }
    return std::format("${:04X}", addr);
}

}  // namespace Hardware
