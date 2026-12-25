#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace Hardware {

template <typename T>
class TripleBuffer {
   public:
    TripleBuffer() = default;
    ~TripleBuffer() = default;
    TripleBuffer(const TripleBuffer&) = delete;
    TripleBuffer& operator=(const TripleBuffer&) = delete;
    TripleBuffer(TripleBuffer&&) = delete;
    TripleBuffer& operator=(TripleBuffer&&) = delete;

    void Publish(const T& source) noexcept {
        if constexpr (std::is_trivially_copyable_v<T>) {
            std::memcpy(&slots[backSlot].value, &source, sizeof(T));
        } else {
            slots[backSlot].value = source;
        }
        backSlot = readySlot.exchange(backSlot, std::memory_order_acq_rel);
        version.store(++producerVersion, std::memory_order_release);
    }

    [[nodiscard]] const T& AcquireLatest() const noexcept {
        const uint32_t currentVersion = version.load(std::memory_order_acquire);
        if (currentVersion != lastAcquiredVersion) {
            frontSlot = readySlot.exchange(frontSlot, std::memory_order_acq_rel);
            lastAcquiredVersion = currentVersion;
        }
        return slots[frontSlot].value;
    }

    [[nodiscard]] uint32_t GetVersion() const noexcept {
        return version.load(std::memory_order_acquire);
    }

    [[nodiscard]] const T& GetFrontBuffer() const noexcept {
        return slots[frontSlot].value;
    }

   private:
    struct alignas(64) AlignedSlot {
        T value{};
    };

    alignas(64) mutable std::atomic<uint8_t> readySlot{1};
    std::atomic<uint32_t> version{1};
    alignas(64) uint8_t backSlot = 2;
    uint32_t producerVersion = 1;
    alignas(64) mutable uint8_t frontSlot = 0;
    mutable uint32_t lastAcquiredVersion = 0;
    alignas(64) mutable std::array<AlignedSlot, 3> slots{};
};

}  // namespace Hardware
