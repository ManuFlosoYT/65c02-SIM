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

#include "Hardware/Core/PageCrossTracker.h"

namespace Control {
class SymbolTable;
}

namespace Hardware {

struct FlameGraphNode {
    uint64_t totalCycles = 0;
    uint64_t selfCycles = 0;
    std::string name;
    std::vector<std::shared_ptr<FlameGraphNode>> children;
    uint32_t callCount = 0;
    uint32_t pageCrossPenalties = 0;
    uint16_t address = 0;
    bool isInterrupt = false;

    std::shared_ptr<FlameGraphNode> FindOrAddChild(uint16_t childAddr, std::string_view childName, bool interrupt);
};

class SubroutineProfiler {
   public:
    static constexpr size_t MAX_CALL_STACK_DEPTH = 128;

    struct Snapshot {
        std::shared_ptr<FlameGraphNode> root;
        uint64_t totalCycles = 0;
        std::vector<PageCrossAlert> pageCrossAlerts;
    };

    SubroutineProfiler();
    ~SubroutineProfiler() = default;

    SubroutineProfiler(const SubroutineProfiler&) = delete;
    SubroutineProfiler& operator=(const SubroutineProfiler&) = delete;
    SubroutineProfiler(SubroutineProfiler&&) = delete;
    SubroutineProfiler& operator=(SubroutineProfiler&&) = delete;

    void SetEnabled(bool enabled);
    [[nodiscard]] bool IsEnabled() const noexcept { return enabled.load(std::memory_order_relaxed); }
    [[nodiscard]] uint64_t GetVersion() const noexcept { return dataVersion.load(std::memory_order_acquire); }

    void Clear();
    void Reset();
    void ClearPageCrossAlerts();
    void ClearAlerts() { ClearPageCrossAlerts(); }

    void SetSymbolTable(const Control::SymbolTable* symTable);

    void OnJSR(uint16_t targetAddr, uint16_t returnAddr, uint64_t currentCycle);
    void OnRTS(uint64_t currentCycle);
    void OnBRK(uint16_t vectorAddr, uint16_t pc, uint64_t currentCycle);
    void OnRTI(uint64_t currentCycle);
    void OnInterrupt(uint16_t vectorAddr, uint64_t currentCycle, std::string_view name);
    void OnPageCross(uint16_t pc, uint16_t baseAddr, uint16_t effectiveAddr);

    [[nodiscard]] Snapshot GetSnapshot() const;

    [[nodiscard]] const PageCrossTracker& GetPageCrossTracker() const { return pageCrossTracker; }
    [[nodiscard]] PageCrossTracker& GetPageCrossTracker() { return pageCrossTracker; }
    [[nodiscard]] size_t GetOverflowDepth() const noexcept { return overflowDepth.load(std::memory_order_relaxed); }

   private:
    struct CallFrame {
        FlameGraphNode* node = nullptr;
        uint64_t startCycle = 0;
        uint64_t childCycles = 0;
        uint16_t returnAddr = 0;
        bool isInterrupt = false;
    };

    FlameGraphNode* FindOrCreateChild(FlameGraphNode* parent, uint16_t childAddr, bool interrupt,
                                      std::string_view explicitName = {});
    void PopFrame(uint64_t currentCycle);
    [[nodiscard]] std::string ResolveName(uint16_t addr) const;

    alignas(64) std::atomic<bool> enabled{false};
    std::atomic<uint64_t> dataVersion{0};
    alignas(64) mutable std::mutex profilerMutex;
    const Control::SymbolTable* symbolTable = nullptr;
    size_t lastSymCount = 0;

    std::shared_ptr<FlameGraphNode> root;
    std::array<CallFrame, MAX_CALL_STACK_DEPTH> callStack{};
    size_t callStackDepth = 0;
    std::atomic<size_t> overflowDepth{0};
    PageCrossTracker pageCrossTracker;
    uint64_t lastCycle = 0;
};

}  // namespace Hardware
