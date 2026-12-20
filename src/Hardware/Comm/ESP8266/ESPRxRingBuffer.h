#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>

#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

class ESPRxRingBuffer {
public:
    ESPRxRingBuffer() : rxBuffer(std::make_unique<Byte[]>(kRxBufferSize)) {}
    ~ESPRxRingBuffer() = default;

    ESPRxRingBuffer(const ESPRxRingBuffer&) = delete;
    ESPRxRingBuffer& operator=(const ESPRxRingBuffer&) = delete;
    ESPRxRingBuffer(ESPRxRingBuffer&&) = delete;
    ESPRxRingBuffer& operator=(ESPRxRingBuffer&&) = delete;

    [[nodiscard]] inline bool HasData() const noexcept {
        return (statusReg.load(std::memory_order_relaxed) & 0x80) != 0;
    }

    [[nodiscard]] inline bool IsFull() const noexcept {
        const uint32_t head = rxHead.load(std::memory_order_acquire);
        const uint32_t tail = rxTail.load(std::memory_order_acquire);
        return (head - tail) >= kRxBackpressureLimit;
    }

    [[nodiscard]] inline Byte GetStatusReg() const noexcept {
        return statusReg.load(std::memory_order_relaxed);
    }

    inline void SetStatusReg(Byte val) noexcept {
        statusReg.store(val);
    }

    inline void Reset() {
        statusReg.store(0, std::memory_order_relaxed);
        ClearIndices();
    }

    inline void ClearIndices() {
        std::lock_guard<std::mutex> lock(rxProducerMutex);
        rxHead.store(0, std::memory_order_relaxed);
        rxTail.store(0, std::memory_order_relaxed);
    }

    inline void SetRxByteCallback(std::function<void(Byte)> cb) {
        std::lock_guard<std::mutex> lock(rxCallbackMutex);
        rxByteCallback = std::move(cb);
    }

    inline bool Push(std::string_view chunk) {
        const std::array<std::string_view, 1> chunks{chunk};
        return PushChunks(chunks);
    }

    inline bool Push(std::string_view header, std::string_view payload) {
        const std::array<std::string_view, 2> chunks{header, payload};
        return PushChunks(chunks);
    }

    inline bool TryPop(Byte& outByte) {
        const uint32_t tail = rxTail.load(std::memory_order_relaxed);
        const uint32_t head = rxHead.load(std::memory_order_acquire);
        if (tail == head) {
            if ((statusReg.load(std::memory_order_relaxed) & 0x80) != 0) {
                statusReg.fetch_and(0x7F, std::memory_order_seq_cst);
                if (rxHead.load(std::memory_order_seq_cst) != tail) {
                    statusReg.fetch_or(0x80, std::memory_order_release);
                }
            }
            return false;
        }

        outByte = rxBuffer[tail & kRxBufferMask];
        const uint32_t nextTail = tail + 1;
        rxTail.store(nextTail, std::memory_order_release);
        if (nextTail == head) {
            // Re-check rxHead after clearing bit 7 to avoid losing a concurrent producer push.
            statusReg.fetch_and(0x7F, std::memory_order_seq_cst);
            if (rxHead.load(std::memory_order_seq_cst) != nextTail) {
                statusReg.fetch_or(0x80, std::memory_order_release);
            }
        }
        return true;
    }

private:
    static constexpr size_t kRxBufferSize = 65536;
    static constexpr uint32_t kRxBufferMask = 0xFFFFU;
    static constexpr uint32_t kRxBackpressureLimit = 2048;

    inline bool PushChunks(std::span<const std::string_view> chunks) {
        size_t totalSize = 0;
        for (std::string_view chunk : chunks) {
            totalSize += chunk.size();
        }
        if (totalSize == 0) {
            return false;
        }

        bool enqueued = false;
        {
            std::lock_guard<std::mutex> lock(rxProducerMutex);
            const uint32_t head = rxHead.load(std::memory_order_relaxed);
            const uint32_t tail = rxTail.load(std::memory_order_acquire);
            if (static_cast<size_t>(head - tail) + totalSize <= kRxBufferSize) {
                size_t offset = 0;
                for (std::string_view chunk : chunks) {
                    for (char chr : chunk) {
                        rxBuffer[(head + offset) & kRxBufferMask] = static_cast<Byte>(chr);
                        ++offset;
                    }
                }
                rxHead.store(head + static_cast<uint32_t>(totalSize), std::memory_order_seq_cst);
                statusReg.fetch_or(0x80, std::memory_order_seq_cst);
                enqueued = true;
            }
        }

        if (enqueued) {
            std::function<void(Byte)> callbackCopy;
            {
                std::lock_guard<std::mutex> cbLock(rxCallbackMutex);
                callbackCopy = rxByteCallback;
            }
            if (callbackCopy) {
                for (std::string_view chunk : chunks) {
                    for (char chr : chunk) {
                        callbackCopy(static_cast<Byte>(chr));
                    }
                }
            }
        }
        return enqueued;
    }

    // Separate statusReg onto its own cache line to eliminate CL0 false sharing with HasPendingInput().
    alignas(64) std::atomic<Byte> statusReg{0};
    alignas(64) std::atomic<uint32_t> rxHead{0};
    alignas(64) std::atomic<uint32_t> rxTail{0};
    std::unique_ptr<Byte[]> rxBuffer;
    mutable std::mutex rxProducerMutex;
    mutable std::mutex rxCallbackMutex;
    std::function<void(Byte)> rxByteCallback;
};

}  // namespace Hardware
