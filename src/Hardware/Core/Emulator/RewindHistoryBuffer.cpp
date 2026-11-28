#include "Hardware/Core/Emulator/RewindHistoryBuffer.h"

#include <cstring>
#include <utility>

namespace Core {

SnapshotDelta RewindHistoryBuffer::CreateXORDiff(const std::string& oldState, const std::string& newState, uint64_t cycles,
                                                uint64_t instructions) {
    SnapshotDelta delta;
    delta.totalCycles = cycles;
    delta.totalInstructions = instructions;

    if (oldState.empty() || oldState.size() != newState.size()) {
        delta.fullState = oldState;
        return delta;
    }

    const size_t len = oldState.size();
    const char* oldPtr = oldState.data();
    const char* newPtr = newState.data();
    size_t i = 0;
    size_t totalDiffBytes = 0;

    while (i < len) {
        while (i + sizeof(uint64_t) <= len) {
            uint64_t oldWord = 0;
            uint64_t newWord = 0;
            std::memcpy(&oldWord, oldPtr + i, sizeof(uint64_t));
            std::memcpy(&newWord, newPtr + i, sizeof(uint64_t));
            if (oldWord != newWord) {
                break;
            }
            i += sizeof(uint64_t);
        }
        while (i < len && oldPtr[i] == newPtr[i]) {
            ++i;
        }
        if (i >= len) {
            break;
        }

        const size_t start = i;
        while (i < len && oldPtr[i] != newPtr[i]) {
            ++i;
        }

        const size_t runLen = i - start;
        const size_t blobOffset = delta.xorBlob.size();
        delta.xorBlob.resize(blobOffset + runLen);
        uint8_t* dst = delta.xorBlob.data() + blobOffset;
        for (size_t j = 0; j < runLen; ++j) {
            dst[j] = static_cast<uint8_t>(oldPtr[start + j] ^ newPtr[start + j]);
        }
        delta.runs.push_back({.offset = static_cast<uint32_t>(start), .length = static_cast<uint32_t>(runLen)});
        totalDiffBytes += runLen;
    }

    if (totalDiffBytes * 5 > len * 2) {
        delta.runs.clear();
        delta.xorBlob.clear();
        delta.fullState = oldState;
    }

    return delta;
}

void RewindHistoryBuffer::ApplyXORDiff(std::string& state, const SnapshotDelta& delta) {
    if (!delta.fullState.empty()) {
        state = delta.fullState;
        return;
    }

    char* statePtr = state.data();
    const size_t stateSize = state.size();
    const uint8_t* blobPtr = delta.xorBlob.data();
    const size_t blobSize = delta.xorBlob.size();
    size_t blobOffset = 0;

    for (const auto& run : delta.runs) {
        if (static_cast<size_t>(run.offset) + run.length <= stateSize && blobOffset + run.length <= blobSize) {
            for (size_t j = 0; j < run.length; ++j) {
                statePtr[run.offset + j] ^= static_cast<char>(blobPtr[blobOffset + j]);
            }
        }
        blobOffset += run.length;
    }
}

void RewindHistoryBuffer::PushDeltaLocked(SnapshotDelta&& delta, std::string& currentStateStr, std::string& prevState,
                                            uint64_t currentCycles, uint64_t currentInstructions) {
    const size_t tail = (head + count) % MAX_REWIND_STATES;
    rewindBuffer[tail] = std::move(delta);
    if (count < MAX_REWIND_STATES) {
        ++count;
    } else {
        head = (head + 1) % MAX_REWIND_STATES;
    }
    canRewind.store(true, std::memory_order_release);

    lastCapturedState = std::move(currentStateStr);
    currentStateStr = std::move(prevState);
    lastCapturedCycles = currentCycles;
    lastCapturedInstructions = currentInstructions;
}

void RewindHistoryBuffer::PushState(std::string& currentStateStr, uint64_t currentCycles, uint64_t currentInstructions) {
    std::string prevState;
    uint64_t prevCycles = 0;
    uint64_t prevInstructions = 0;
    uint64_t epoch = 0;

    {
        std::scoped_lock lock(rewindMutex);
        if (lastCapturedState.empty()) {
            std::swap(lastCapturedState, currentStateStr);
            lastCapturedCycles = currentCycles;
            lastCapturedInstructions = currentInstructions;
            return;
        }
        epoch = stateEpoch;
        prevState = std::move(lastCapturedState);
        prevCycles = lastCapturedCycles;
        prevInstructions = lastCapturedInstructions;
    }

    // Diff outside rewindMutex so concurrent Clear()/CanRewind() never wait on a full-state XOR scan
    SnapshotDelta delta = CreateXORDiff(prevState, currentStateStr, prevCycles, prevInstructions);

    std::scoped_lock lock(rewindMutex);
    if (stateEpoch != epoch) {
        return;
    }
    PushDeltaLocked(std::move(delta), currentStateStr, prevState, currentCycles, currentInstructions);
}

void RewindHistoryBuffer::PushPreStepState(std::string& currentStateStr, uint64_t currentCycles,
                                           uint64_t currentInstructions) {
    std::string prevState;
    uint64_t prevCycles = 0;
    uint64_t prevInstructions = 0;
    uint64_t epoch = 0;

    {
        std::scoped_lock lock(rewindMutex);
        if (lastCapturedState.empty()) {
            std::swap(lastCapturedState, currentStateStr);
            lastCapturedCycles = currentCycles;
            lastCapturedInstructions = currentInstructions;
            return;
        }
        epoch = stateEpoch;
        prevState = std::move(lastCapturedState);
        prevCycles = lastCapturedCycles;
        prevInstructions = lastCapturedInstructions;
    }

    SnapshotDelta delta = CreateXORDiff(prevState, currentStateStr, prevCycles, prevInstructions);

    std::scoped_lock lock(rewindMutex);
    if (stateEpoch != epoch) {
        return;
    }

    if (delta.runs.empty() && delta.fullState.empty()) {
        lastCapturedState = std::move(prevState);
        return;
    }
    PushDeltaLocked(std::move(delta), currentStateStr, prevState, currentCycles, currentInstructions);
}

bool RewindHistoryBuffer::PopRewind(std::string& outState, uint64_t& outCycles, uint64_t& outInstructions) {
    std::scoped_lock lock(rewindMutex);
    if (count == 0) {
        return false;
    }

    ++stateEpoch;
    --count;
    const size_t backIdx = (head + count) % MAX_REWIND_STATES;
    SnapshotDelta delta = std::move(rewindBuffer[backIdx]);
    rewindBuffer[backIdx] = SnapshotDelta{};
    canRewind.store(count > 0, std::memory_order_release);

    ApplyXORDiff(lastCapturedState, delta);

    lastCapturedCycles = delta.totalCycles;
    lastCapturedInstructions = delta.totalInstructions;
    outState = lastCapturedState;
    outCycles = delta.totalCycles;
    outInstructions = delta.totalInstructions;
    return true;
}

bool RewindHistoryBuffer::CanRewind() const noexcept {
    return canRewind.load(std::memory_order_acquire);
}

void RewindHistoryBuffer::Clear() {
    std::scoped_lock lock(rewindMutex);
    ++stateEpoch;
    for (size_t i = 0; i < count; ++i) {
        const size_t idx = (head + i) % MAX_REWIND_STATES;
        rewindBuffer[idx] = SnapshotDelta{};
    }
    head = 0;
    count = 0;
    canRewind.store(false, std::memory_order_release);
    lastCapturedState.clear();
    lastCapturedCycles = 0;
    lastCapturedInstructions = 0;
    rewindSliceCounter = 0;
}

void RewindHistoryBuffer::SetEnabled(bool enabled) {
    rewindSnapshotsEnabled.store(enabled, std::memory_order_relaxed);
    if (!enabled) {
        Clear();
    }
}

void RewindHistoryBuffer::SetInterval(int n) noexcept {
    if (n > 0) {
        rewindInterval.store(n, std::memory_order_relaxed);
    }
}

bool RewindHistoryBuffer::ShouldCaptureOnSlice() noexcept {
    if (rewindSnapshotsEnabled.load(std::memory_order_relaxed)) {
        rewindSliceCounter++;
        if (rewindSliceCounter >= rewindInterval.load(std::memory_order_relaxed)) {
            rewindSliceCounter = 0;
            return true;
        }
    }
    return false;
}

}  // namespace Core
