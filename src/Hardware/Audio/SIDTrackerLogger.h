#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "Hardware/Core/Seqlock.h"

namespace Hardware {

struct SIDTrackerFrame {
    uint32_t frameNumber = 0;
    std::array<uint8_t, 0x20> registers{};
    uint32_t writeMask = 0;
};

struct SIDTrackerLogger {
    static constexpr size_t TRACKER_LOG_CAPACITY = 512;

    Seqlock lock;
    std::atomic<bool> enabled{true};
    std::atomic<uint64_t> clearRequestedGen{0};
    std::atomic<uint64_t> clearHandledGen{0};
    uint64_t localClearedGen = 0;

    std::unique_ptr<std::array<SIDTrackerFrame, TRACKER_LOG_CAPACITY>> trackerLog;
    std::atomic<const std::array<SIDTrackerFrame, TRACKER_LOG_CAPACITY>*> trackerLogPtr{nullptr};
    size_t writeHead = 0;
    size_t count = 0;
    SIDTrackerFrame currentTrackerFrame{};

    void SetEnabled(bool isEnabled) noexcept {
        enabled.store(isEnabled, std::memory_order_relaxed);
    }

    [[nodiscard]] bool IsEnabled() const noexcept {
        return enabled.load(std::memory_order_relaxed);
    }

    void Reset() noexcept {
        lock.Write([this]() noexcept {
            writeHead = 0;
            count = 0;
            currentTrackerFrame = {};
            const uint64_t req = clearRequestedGen.load(std::memory_order_acquire);
            localClearedGen = req;
            clearHandledGen.store(req, std::memory_order_release);
        });
    }

    void LogWrite(uint8_t reg, uint8_t data, bool emulationPaused) {
        if (!enabled.load(std::memory_order_relaxed)) {
            return;
        }
        SyncPendingClear();
        currentTrackerFrame.registers[reg & 0x1FU] = data;
        currentTrackerFrame.writeMask |= (1U << (reg & 0x1FU));
        if (emulationPaused) {
            PushCurrentFrame();
        }
    }

    void CommitFrame() {
        if (!enabled.load(std::memory_order_relaxed)) {
            return;
        }
        SyncPendingClear();
        if (currentTrackerFrame.writeMask != 0) {
            PushCurrentFrame();
        } else {
            ++currentTrackerFrame.frameNumber;
        }
    }

    void GetTrackerLog(std::vector<SIDTrackerFrame>& outLog) const {
        outLog.clear();
        if (clearHandledGen.load(std::memory_order_acquire) != clearRequestedGen.load(std::memory_order_acquire)) {
            return;
        }
        const auto* const logPtr = trackerLogPtr.load(std::memory_order_acquire);
        if (logPtr == nullptr) {
            return;
        }
        size_t snapCount = 0;
        outLog.resize(TRACKER_LOG_CAPACITY);
        lock.ReadValidated([&]() noexcept {
            snapCount = count;
            const size_t snapHead = writeHead;
            if (snapCount > TRACKER_LOG_CAPACITY) {
                return false;
            }
            if (snapCount > 0U) {
                const size_t startIdx = (snapHead + TRACKER_LOG_CAPACITY - snapCount) & (TRACKER_LOG_CAPACITY - 1U);
                for (size_t i = 0; i < snapCount; ++i) {
                    outLog[i] = (*logPtr)[(startIdx + i) & (TRACKER_LOG_CAPACITY - 1U)];
                }
            }
            return true;
        });
        if (clearHandledGen.load(std::memory_order_acquire) != clearRequestedGen.load(std::memory_order_acquire)) {
            outLog.clear();
            return;
        }
        outLog.erase(outLog.begin() + static_cast<std::ptrdiff_t>(snapCount), outLog.end());
    }

    void Clear() noexcept {
        clearRequestedGen.fetch_add(1U, std::memory_order_release);
    }

   private:
    void SyncPendingClear() noexcept {
        const uint64_t req = clearRequestedGen.load(std::memory_order_acquire);
        if (req != localClearedGen) [[unlikely]] {
            lock.Write([this, req]() noexcept {
                writeHead = 0;
                count = 0;
                currentTrackerFrame.writeMask = 0;
                localClearedGen = req;
                clearHandledGen.store(req, std::memory_order_release);
            });
        }
    }

    void PushCurrentFrame() {
        if (!trackerLog) [[unlikely]] {
            trackerLog = std::make_unique<std::array<SIDTrackerFrame, TRACKER_LOG_CAPACITY>>();
            trackerLogPtr.store(trackerLog.get(), std::memory_order_release);
        }
        lock.Write([this]() noexcept {
            (*trackerLog)[writeHead] = currentTrackerFrame;
            writeHead = (writeHead + 1U) & (TRACKER_LOG_CAPACITY - 1U);
            if (count < TRACKER_LOG_CAPACITY) {
                ++count;
            }
            currentTrackerFrame.writeMask = 0;
            ++currentTrackerFrame.frameNumber;
        });
    }
};

}  // namespace Hardware
