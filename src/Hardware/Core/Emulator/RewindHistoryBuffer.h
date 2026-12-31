#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace Core {

struct SnapshotDelta {
    struct Run {
        uint32_t offset = 0;
        uint32_t length = 0;
    };
    std::vector<uint8_t> xorBlob;
    std::vector<Run> runs;
    std::string fullState;
    std::string oldTail;
    uint32_t oldSize = 0;
    bool hasSizeChange = false;
    bool isFullState = false;
    uint64_t totalCycles = 0;
    uint64_t totalInstructions = 0;
};

class RewindHistoryBuffer {
public:
    RewindHistoryBuffer() = default;

    static SnapshotDelta CreateXORDiff(const std::string& oldState, const std::string& newState, uint64_t cycles,
                                       uint64_t instructions);
    static void CreateXORDiff(SnapshotDelta& delta, const std::string& oldState, const std::string& newState,
                              uint64_t cycles, uint64_t instructions);
    static void ApplyXORDiff(std::string& state, const SnapshotDelta& delta);

    void PushState(std::string& currentStateStr, uint64_t currentCycles, uint64_t currentInstructions);
    void PushPreStepState(std::string& currentStateStr, uint64_t currentCycles, uint64_t currentInstructions);
    bool PopRewind(std::string& outState, uint64_t& outCycles, uint64_t& outInstructions);

    [[nodiscard]] bool CanRewind() const noexcept;
    void Clear();

    void SetEnabled(bool enabled);
    [[nodiscard]] bool IsEnabled() const noexcept { return rewindSnapshotsEnabled.load(std::memory_order_relaxed); }

    bool ShouldCaptureOnSlice() noexcept;

private:
    void PushStateImpl(std::string& currentStateStr, uint64_t currentCycles, uint64_t currentInstructions,
                       bool skipIfUnchanged);
    void ClearLocked(bool releaseCapacity);
    void PushDeltaLocked(SnapshotDelta&& delta, std::string& currentStateStr, std::string& prevState,
                         uint64_t currentCycles, uint64_t currentInstructions);

    static constexpr size_t MAX_REWIND_STATES = 600;

    std::vector<SnapshotDelta> rewindBuffer;
    SnapshotDelta scratchDelta;
    size_t head = 0;
    size_t count = 0;
    uint64_t stateEpoch = 0;

    std::string lastCapturedState;
    uint64_t lastCapturedCycles = 0;
    uint64_t lastCapturedInstructions = 0;
    mutable std::mutex rewindMutex;

    std::atomic<int> rewindInterval{1};
    std::atomic<bool> rewindSnapshotsEnabled{true};
    std::atomic<bool> canRewind{false};
    int rewindSliceCounter = 0;
};

}  // namespace Core
