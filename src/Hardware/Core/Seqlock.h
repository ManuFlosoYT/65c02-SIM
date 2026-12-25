#pragma once

#include <atomic>
#include <cstdint>
#include <thread>
#include <utility>

namespace Hardware {

class Seqlock {
   public:
    Seqlock() = default;
    ~Seqlock() = default;
    Seqlock(const Seqlock&) = delete;
    Seqlock& operator=(const Seqlock&) = delete;
    Seqlock(Seqlock&&) = delete;
    Seqlock& operator=(Seqlock&&) = delete;

    template <typename Fn>
    void Write(Fn&& fn) noexcept {
        const uint32_t s = seq.load(std::memory_order_relaxed);
        seq.store(s + 1U, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        std::forward<Fn>(fn)();
        seq.store(s + 2U, std::memory_order_release);
    }

    template <typename Fn>
    void Read(const Fn& fn) const noexcept {
        while (true) {
            const uint32_t s1 = seq.load(std::memory_order_acquire);
            if ((s1 & 1U) != 0U) {
                std::this_thread::yield();
                continue;
            }
            fn();
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq.load(std::memory_order_relaxed) == s1) {
                return;
            }
        }
    }

    template <typename Fn>
    void ReadValidated(const Fn& fn) const noexcept {
        while (true) {
            const uint32_t s1 = seq.load(std::memory_order_acquire);
            if ((s1 & 1U) != 0U) {
                std::this_thread::yield();
                continue;
            }
            if (!fn()) {
                continue;
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq.load(std::memory_order_relaxed) == s1) {
                return;
            }
        }
    }

   private:
    alignas(64) std::atomic<uint32_t> seq{0};
};

}  // namespace Hardware
