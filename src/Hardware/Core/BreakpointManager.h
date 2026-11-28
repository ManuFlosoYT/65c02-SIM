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
    void ClearWatchpointHit();

    [[nodiscard]] bool HasAnyBreakpointsFast() const noexcept { return hasAnyBreakpoints.load(std::memory_order_relaxed); }
    [[nodiscard]] bool HasComplexBreakpoints() const noexcept { return hasComplexBreakpoints.load(std::memory_order_relaxed); }
    [[nodiscard]] bool IsPCBreakpoint(uint16_t address) const noexcept {
        return (pcBreakpointMask[address >> 6].load(std::memory_order_relaxed) & (1ULL << (address & 63U))) != 0;
    }
    [[nodiscard]] uint64_t GetVersion() const noexcept { return version.load(std::memory_order_acquire); }

    static bool ValidateExpression(std::string_view expr, std::string* outError = nullptr) {
        return BreakpointConditionEvaluator::ValidateExpression(expr, outError);
    }

    [[nodiscard]] const BreakpointConditionEvaluator& GetConditionEvaluator() const { return conditionEvaluator; }

   private:
    void UpdateFastPath();

    // Hot read-mostly state isolated from bpMutex and mutated vectors
    alignas(64) std::atomic<bool> hasAnyBreakpoints{false};
    std::atomic<bool> hasComplexBreakpoints{false};
    std::atomic<bool> hasWatchpoints{false};
    std::atomic<uint64_t> version{0};
    std::array<std::atomic<uint64_t>, 1024> pcBreakpointMask{};
    std::array<std::atomic<uint64_t>, 1024> watchpointWriteMask{};

    alignas(64) mutable std::mutex bpMutex;
    std::vector<Breakpoint> breakpoints;
    std::vector<std::size_t> simplePCBreakpointIndices;
    std::vector<std::size_t> complexBreakpointIndices;
    uint32_t nextId = 1;
    uint16_t watchpointAddress = 0;
    bool watchpointTriggered = false;

    mutable BreakpointConditionEvaluator conditionEvaluator;
};

}  // namespace Hardware
