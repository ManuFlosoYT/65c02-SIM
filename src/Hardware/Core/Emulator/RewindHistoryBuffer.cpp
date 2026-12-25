#include "Hardware/Core/Emulator/RewindHistoryBuffer.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

namespace Core {

namespace {

void ResetDeltaKeepCapacity(SnapshotDelta& delta) noexcept {
    delta.xorBlob.clear();
    delta.runs.clear();
    delta.fullState.clear();
    delta.oldTail.clear();
    delta.oldSize = 0;
    delta.hasSizeChange = false;
    delta.isFullState = false;
    delta.totalCycles = 0;
    delta.totalInstructions = 0;
}

}  // namespace

SnapshotDelta RewindHistoryBuffer::CreateXORDiff(const std::string& oldState, const std::string& newState, uint64_t cycles,
                                                uint64_t instructions) {
    SnapshotDelta delta;
    CreateXORDiff(delta, oldState, newState, cycles, instructions);
    return delta;
}

void RewindHistoryBuffer::CreateXORDiff(SnapshotDelta& delta, const std::string& oldState, const std::string& newState,
                                        uint64_t cycles, uint64_t instructions) {
    ResetDeltaKeepCapacity(delta);
    delta.totalCycles = cycles;
    delta.totalInstructions = instructions;

    if (oldState.empty() || oldState.size() > std::numeric_limits<uint32_t>::max()) {
        std::vector<uint8_t>().swap(delta.xorBlob);
        std::vector<SnapshotDelta::Run>().swap(delta.runs);
        std::string().swap(delta.oldTail);
        delta.fullState = oldState;
        delta.isFullState = true;
        return;
    }

    const size_t oldLen = oldState.size();
    const size_t newLen = newState.size();
    const size_t minLen = std::min(oldLen, newLen);
    const char* oldPtr = oldState.data();
    const char* newPtr = newState.data();
    size_t i = 0;
    size_t totalDiffBytes = 0;

    while (i < minLen) {
        while (i + sizeof(uint64_t) <= minLen) {
            uint64_t oldWord = 0;
            uint64_t newWord = 0;
            std::memcpy(&oldWord, oldPtr + i, sizeof(uint64_t));
            std::memcpy(&newWord, newPtr + i, sizeof(uint64_t));
            if (oldWord != newWord) {
                break;
            }
            i += sizeof(uint64_t);
        }
        while (i < minLen && oldPtr[i] == newPtr[i]) {
            ++i;
        }
        if (i >= minLen) {
            break;
        }

        const size_t start = i;
        while (i < minLen && oldPtr[i] != newPtr[i]) {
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

    if (oldLen != newLen) {
        delta.hasSizeChange = true;
        delta.oldSize = static_cast<uint32_t>(oldLen);
        if (oldLen > newLen) {
            delta.oldTail.assign(oldPtr + minLen, oldLen - minLen);
        }
    }

    if ((totalDiffBytes + delta.oldTail.size()) * 5 > oldLen * 2) {
        std::vector<uint8_t>().swap(delta.xorBlob);
        std::vector<SnapshotDelta::Run>().swap(delta.runs);
        std::string().swap(delta.oldTail);
        delta.hasSizeChange = false;
        delta.oldSize = 0;
        delta.isFullState = true;
        delta.fullState = oldState;
    } else if (delta.fullState.capacity() > 64) {
        std::string().swap(delta.fullState);
    }
}

void RewindHistoryBuffer::ApplyXORDiff(std::string& state, const SnapshotDelta& delta) {
    if (delta.isFullState || !delta.fullState.empty()) {
        state = delta.fullState;
        return;
    }

    const size_t currentSize = state.size();
    const size_t targetSize = delta.hasSizeChange ? static_cast<size_t>(delta.oldSize) : currentSize;
    const size_t diffLimit = std::min(currentSize, targetSize);

    char* statePtr = state.data();
    const uint8_t* blobPtr = delta.xorBlob.data();
    const size_t blobSize = delta.xorBlob.size();
    size_t blobOffset = 0;

    for (const auto& run : delta.runs) {
        if (static_cast<size_t>(run.offset) + run.length <= diffLimit && blobOffset + run.length <= blobSize) {
            for (size_t j = 0; j < run.length; ++j) {
                statePtr[run.offset + j] ^= static_cast<char>(blobPtr[blobOffset + j]);
            }
        }
        blobOffset += run.length;
    }

    if (delta.hasSizeChange) {
        if (targetSize < currentSize) {
            state.resize(targetSize);
        } else if (targetSize > currentSize) {
            state.append(delta.oldTail);
        }
    }
}

void RewindHistoryBuffer::PushDeltaLocked(SnapshotDelta&& delta, std::string& currentStateStr, std::string& prevState,
                                            uint64_t currentCycles, uint64_t currentInstructions) {
    if (rewindBuffer.empty()) {
        rewindBuffer.resize(MAX_REWIND_STATES);
    }
    const size_t tail = (head + count) % MAX_REWIND_STATES;
    if (count < MAX_REWIND_STATES) {
        ++count;
    } else {
        scratchDelta = std::move(rewindBuffer[tail]);
        head = (head + 1) % MAX_REWIND_STATES;
    }
    rewindBuffer[tail] = std::move(delta);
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
    SnapshotDelta delta;

    {
        std::scoped_lock lock(rewindMutex);
        if (rewindBuffer.empty()) {
            rewindBuffer.resize(MAX_REWIND_STATES);
        }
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
        // Reuse evicted or unused slot capacity without touching the live victim until commit
        if (count < MAX_REWIND_STATES) {
            delta = std::move(rewindBuffer[(head + count) % MAX_REWIND_STATES]);
        } else {
            delta = std::move(scratchDelta);
        }
    }

    // Diff outside rewindMutex so concurrent Clear()/CanRewind() never wait on a full-state XOR scan
    CreateXORDiff(delta, prevState, currentStateStr, prevCycles, prevInstructions);

    std::scoped_lock lock(rewindMutex);
    if (stateEpoch != epoch) {
        scratchDelta = std::move(delta);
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
    SnapshotDelta delta;

    {
        std::scoped_lock lock(rewindMutex);
        if (rewindBuffer.empty()) {
            rewindBuffer.resize(MAX_REWIND_STATES);
        }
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
        if (count < MAX_REWIND_STATES) {
            delta = std::move(rewindBuffer[(head + count) % MAX_REWIND_STATES]);
        } else {
            delta = std::move(scratchDelta);
        }
    }

    CreateXORDiff(delta, prevState, currentStateStr, prevCycles, prevInstructions);

    std::scoped_lock lock(rewindMutex);
    if (stateEpoch != epoch) {
        scratchDelta = std::move(delta);
        return;
    }

    if (delta.runs.empty() && !delta.isFullState && !delta.hasSizeChange) {
        lastCapturedState = std::move(prevState);
        scratchDelta = std::move(delta);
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
    canRewind.store(count > 0, std::memory_order_release);

    ApplyXORDiff(lastCapturedState, delta);

    lastCapturedCycles = delta.totalCycles;
    lastCapturedInstructions = delta.totalInstructions;
    outState = lastCapturedState;
    outCycles = delta.totalCycles;
    outInstructions = delta.totalInstructions;

    ResetDeltaKeepCapacity(delta);
    rewindBuffer[backIdx] = std::move(delta);
    return true;
}

bool RewindHistoryBuffer::CanRewind() const noexcept {
    return canRewind.load(std::memory_order_acquire);
}

void RewindHistoryBuffer::Clear() {
    std::scoped_lock lock(rewindMutex);
    ++stateEpoch;
    if (!rewindBuffer.empty()) {
        for (size_t i = 0; i < count; ++i) {
            const size_t idx = (head + i) % MAX_REWIND_STATES;
            rewindBuffer[idx] = SnapshotDelta{};
        }
    }
    scratchDelta = SnapshotDelta{};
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
        std::scoped_lock lock(rewindMutex);
        ++stateEpoch;
        rewindBuffer.clear();
        rewindBuffer.shrink_to_fit();
        scratchDelta = SnapshotDelta{};
        head = 0;
        count = 0;
        canRewind.store(false, std::memory_order_release);
        std::string().swap(lastCapturedState);
        lastCapturedCycles = 0;
        lastCapturedInstructions = 0;
        rewindSliceCounter = 0;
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
