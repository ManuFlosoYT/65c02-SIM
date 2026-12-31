#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Core/BreakpointConditionEvaluator.h"
#include "Hardware/Core/HardwareConstants.h"

namespace Hardware {

class CPU;
class Bus;

class BreakpointManager {
   public:
    BreakpointManager();
    ~BreakpointManager();
    BreakpointManager(const BreakpointManager&) = delete;
    BreakpointManager& operator=(const BreakpointManager&) = delete;
    BreakpointManager(BreakpointManager&&) = delete;
    BreakpointManager& operator=(BreakpointManager&&) = delete;

    uint32_t AddBreakpoint(Breakpoint breakpoint);
    void RemoveBreakpoint(uint32_t breakpointId);
    void SetEnabled(uint32_t breakpointId, bool enabled);
    void ClearAll();

    uint32_t Evaluate(const CPU& cpu, const Bus& bus);
    [[nodiscard]] bool HasWatchpointsFast() const { return hasWatchpoints.load(std::memory_order_relaxed); }

    [[nodiscard]] std::vector<Breakpoint> GetBreakpointsSnapshot() const;

    void NotifyWrite(uint16_t address, uint8_t value);

    [[nodiscard]] bool HasAnyBreakpointsFast() const noexcept { return hasAnyBreakpoints.load(std::memory_order_relaxed); }
    [[nodiscard]] bool HasComplexBreakpoints() const noexcept { return hasComplexBreakpoints.load(std::memory_order_relaxed); }
    [[nodiscard]] bool HasAlwaysComplexFast() const noexcept { return hasAlwaysComplex.load(std::memory_order_relaxed); }
    [[nodiscard]] bool HasWatchpointTriggeredFast() const noexcept {
        return watchpointTriggered.load(std::memory_order_relaxed);
    }
    [[nodiscard]] bool IsPCBreakpoint(uint16_t address) const noexcept {
        return (pcBreakpointMask[MaskWordIndex(address)].load(std::memory_order_relaxed) & MaskBit(address)) != 0;
    }
    [[nodiscard]] bool NeedsEvaluate(uint16_t pc) const noexcept {
        return hasAnyBreakpoints.load(std::memory_order_relaxed) &&
               (IsPCBreakpoint(pc) || hasAlwaysComplex.load(std::memory_order_relaxed) ||
                watchpointTriggered.load(std::memory_order_relaxed));
    }
    [[nodiscard]] uint64_t GetVersion() const noexcept { return version.load(std::memory_order_acquire); }

    static bool ValidateExpression(std::string_view expr, std::string* outError = nullptr) {
        return BreakpointConditionEvaluator::ValidateExpression(expr, outError);
    }

   private:
    static constexpr size_t kMaskWords = kBusSize / 64U;

    [[nodiscard]] static constexpr size_t MaskWordIndex(uint16_t address) noexcept {
        return static_cast<size_t>(address) >> 6U;
    }

    [[nodiscard]] static constexpr uint64_t MaskBit(uint16_t address) noexcept {
        return 1ULL << (address & 63U);
    }

    uint32_t RecordBreakpointHit(Breakpoint& entry);
    void UpdateFastPath();

    // Hot read-mostly state isolated from bpMutex and mutated vectors
    alignas(kCacheLineSize) std::atomic<bool> hasAnyBreakpoints{false};
    std::atomic<bool> hasComplexBreakpoints{false};
    std::atomic<bool> hasAlwaysComplex{false};
    std::atomic<bool> hasWatchpoints{false};
    std::atomic<bool> watchpointTriggered{false};
    std::atomic<uint16_t> watchpointAddress{0};
    std::atomic<uint64_t> version{0};
    std::array<std::atomic<uint64_t>, kMaskWords> pcBreakpointMask{};
    std::array<std::atomic<uint64_t>, kMaskWords> watchpointWriteMask{};

    alignas(kCacheLineSize) mutable std::mutex bpMutex;
    std::vector<Breakpoint> breakpoints;
    std::vector<std::size_t> simplePCBreakpointIndices;
    std::vector<std::size_t> pcGatedComplexIndices;
    std::vector<std::size_t> watchpointGatedComplexIndices;
    std::vector<std::size_t> alwaysComplexIndices;
    uint32_t nextId = 1;

    mutable BreakpointConditionEvaluator conditionEvaluator;
};

}  // namespace Hardware
