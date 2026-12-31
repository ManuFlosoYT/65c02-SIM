#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>

#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

class ESPRxRingBuffer {
public:
    ESPRxRingBuffer() = default;
    ~ESPRxRingBuffer() = default;

    ESPRxRingBuffer(const ESPRxRingBuffer&) = delete;
    ESPRxRingBuffer& operator=(const ESPRxRingBuffer&) = delete;
    ESPRxRingBuffer(ESPRxRingBuffer&&) = delete;
    ESPRxRingBuffer& operator=(ESPRxRingBuffer&&) = delete;

    [[nodiscard]] inline bool HasData() const noexcept {
        return (statusReg.load(std::memory_order_relaxed) & kRxReadyBit) != 0U;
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
        hasCallback.store(static_cast<bool>(rxByteCallback), std::memory_order_release);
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
            if ((statusReg.load(std::memory_order_relaxed) & kRxReadyBit) != 0U) {
                ClearReadyIfEmpty(tail);
            }
            return false;
        }

        outByte = rxBuffer[tail & kRxBufferMask];
        const uint32_t nextTail = tail + 1;
        rxTail.store(nextTail, std::memory_order_release);
        if (nextTail == head) {
            // Re-check rxHead after clearing bit 7 to avoid losing a concurrent producer push.
            ClearReadyIfEmpty(nextTail);
        }
        return true;
    }

private:
    static constexpr size_t kRxBufferSize = 65536;
    static constexpr uint32_t kRxBufferMask = 0xFFFFU;
    static constexpr uint32_t kRxBackpressureLimit = 2048;
    static constexpr Byte kRxReadyBit = 0x80U;
    static constexpr Byte kRxReadyClearMask = 0x7FU;

    [[gnu::always_inline]] inline void ClearReadyIfEmpty(uint32_t expectedHead) noexcept {
        statusReg.fetch_and(kRxReadyClearMask, std::memory_order_seq_cst);
        if (rxHead.load(std::memory_order_seq_cst) != expectedHead) {
            statusReg.fetch_or(kRxReadyBit, std::memory_order_release);
        }
    }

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
                if (!rxBuffer) {
                    rxBuffer = std::make_unique<Byte[]>(kRxBufferSize);
                }
                uint32_t writePos = head & kRxBufferMask;
                for (std::string_view chunk : chunks) {
                    if (chunk.empty()) {
                        continue;
                    }
                    const size_t firstPart = std::min(chunk.size(), kRxBufferSize - writePos);
                    std::memcpy(rxBuffer.get() + writePos, chunk.data(), firstPart);
                    if (firstPart < chunk.size()) {
                        std::memcpy(rxBuffer.get(), chunk.data() + firstPart, chunk.size() - firstPart);
                    }
                    writePos = (writePos + static_cast<uint32_t>(chunk.size())) & kRxBufferMask;
                }
                rxHead.store(head + static_cast<uint32_t>(totalSize), std::memory_order_seq_cst);
                statusReg.fetch_or(kRxReadyBit, std::memory_order_seq_cst);
                enqueued = true;
            }
        }

        if (enqueued && hasCallback.load(std::memory_order_acquire)) {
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
    std::atomic<bool> hasCallback{false};
    mutable std::mutex rxProducerMutex;
    mutable std::mutex rxCallbackMutex;
    std::function<void(Byte)> rxByteCallback;
};

}  // namespace Hardware
