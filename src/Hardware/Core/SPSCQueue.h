#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <type_traits>
#include <utility>

namespace Hardware {

template <typename T, size_t N>
class SPSCQueue {
    static_assert(N > 0, "SPSCQueue capacity N must be positive");

    // Separate producer, consumer, and buffer onto distinct cache lines to prevent false sharing.
    alignas(64) std::atomic<size_t> tail{0};
    size_t cachedHead{0};
    alignas(64) std::atomic<size_t> head{0};
    size_t cachedTail{0};
    alignas(64) std::array<T, N> buffer{};

    [[nodiscard]] static constexpr size_t next_index(size_t idx) noexcept {
        if constexpr (std::has_single_bit(N)) {
            return (idx + 1) & (N - 1);
        } else {
            return (idx + 1) % N;
        }
    }

   public:
    SPSCQueue() = default;

    bool push(T&& item) noexcept(std::is_nothrow_move_assignable_v<T>) {
        const auto current_tail = tail.load(std::memory_order_relaxed);
        const auto next_tail = next_index(current_tail);
        if (next_tail == cachedHead) [[unlikely]] {
            cachedHead = head.load(std::memory_order_acquire);
            if (next_tail == cachedHead) [[unlikely]] {
                return false;
            }
        }
        buffer[current_tail] = std::move(item);
        tail.store(next_tail, std::memory_order_release);
        return true;
    }

    bool push(const T& item) noexcept(std::is_nothrow_copy_assignable_v<T>) {
        const auto current_tail = tail.load(std::memory_order_relaxed);
        const auto next_tail = next_index(current_tail);
        if (next_tail == cachedHead) [[unlikely]] {
            cachedHead = head.load(std::memory_order_acquire);
            if (next_tail == cachedHead) [[unlikely]] {
                return false;
            }
        }
        buffer[current_tail] = item;
        tail.store(next_tail, std::memory_order_release);
        return true;
    }

    bool pop(T& item) noexcept(std::is_nothrow_move_assignable_v<T>) {
        const auto current_head = head.load(std::memory_order_relaxed);
        if (current_head == cachedTail) [[unlikely]] {
            cachedTail = tail.load(std::memory_order_acquire);
            if (current_head == cachedTail) [[unlikely]] {
                return false;
            }
        }
        item = std::move(buffer[current_head]);
        head.store(next_index(current_head), std::memory_order_release);
        return true;
    }

    [[nodiscard]] bool empty() const noexcept {
        return head.load(std::memory_order_acquire) == tail.load(std::memory_order_acquire);
    }

    [[nodiscard]] size_t size() const noexcept {
        const auto h = head.load(std::memory_order_acquire);
        const auto t = tail.load(std::memory_order_acquire);
        if (t >= h) {
            return t - h;
        }
        return N - (h - t);
    }

    void clear() noexcept {
        head.store(0, std::memory_order_release);
        tail.store(0, std::memory_order_release);
        cachedHead = 0;
        cachedTail = 0;
    }
};

}  // namespace Hardware

namespace Core {
using Hardware::SPSCQueue;
}
