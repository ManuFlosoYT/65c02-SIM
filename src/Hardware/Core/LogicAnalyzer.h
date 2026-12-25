#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace Hardware {

struct LogicSample {
    uint64_t cycle = 0;
    uint16_t address = 0;
    uint8_t data = 0;
    uint8_t rw : 1 = 1;
    uint8_t sync : 1 = 0;
    uint8_t rdy : 1 = 1;
    uint8_t irq : 1 = 0;
    uint8_t nmi : 1 = 0;
    uint8_t ca1 : 1 = 1;
    uint8_t ca2 : 1 = 1;
    uint8_t cb1 : 1 = 1;
    uint8_t cb2 : 1 = 1;
    uint8_t spiCs : 1 = 1;
    uint8_t spiClk : 1 = 0;
    uint8_t spiMosi : 1 = 0;
    uint8_t spiMiso : 1 = 0;
    uint8_t uartTx : 1 = 1;
    uint8_t uartRx : 1 = 1;
    uint8_t portA = 0;
    uint8_t portB = 0;
};

static_assert(sizeof(LogicSample) == 16);

class LogicAnalyzer {
   public:
    static constexpr size_t BUFFER_SIZE = 4096;
    static_assert(std::has_single_bit(BUFFER_SIZE));

    LogicAnalyzer() = default;

    void Reset() noexcept {
        writeIndex.store(0, std::memory_order_release);
        frozen.store(false, std::memory_order_relaxed);
    }

    void EnsureAllocated() noexcept;

    inline void RecordSample(const LogicSample& sample) noexcept {
        if (frozen.load(std::memory_order_relaxed)) {
            return;
        }
        if (!buffer) [[unlikely]] {
            EnsureAllocated();
            if (!buffer) {
                return;
            }
        }
        const uint64_t idx = writeIndex.load(std::memory_order_relaxed);
        (*buffer)[idx & (BUFFER_SIZE - 1)] = sample;
        writeIndex.store(idx + 1, std::memory_order_release);
    }

    [[nodiscard]] uint64_t GetTotalSamples() const noexcept { return writeIndex.load(std::memory_order_acquire); }
    [[nodiscard]] size_t GetCount() const noexcept;
    [[nodiscard]] LogicSample GetSample(size_t reverseOffset) const noexcept;
    [[nodiscard]] LogicSample GetSampleByIndex(uint64_t absoluteIndex) const noexcept;
    size_t CopyRecentSamples(std::span<LogicSample> out, uint64_t& outWriteIdx) const noexcept;
    [[nodiscard]] bool IsFrozen() const noexcept { return frozen.load(std::memory_order_relaxed); }
    void SetFrozen(bool freeze) noexcept { frozen.store(freeze, std::memory_order_relaxed); }
    void Clear() noexcept { writeIndex.store(0, std::memory_order_release); }

   private:
    std::unique_ptr<std::array<LogicSample, BUFFER_SIZE>> buffer;
    alignas(64) std::atomic<uint64_t> writeIndex{0};
    alignas(64) std::atomic<bool> frozen{false};
};

}  // namespace Hardware

