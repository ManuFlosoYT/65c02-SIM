#pragma once

#include <array>
#include <cstdint>
#include <iosfwd>

namespace Hardware {

inline constexpr std::array<uint16_t, 16> RATE_COUNTER_PERIODS = {
      9,     32,     63,     95,    149,    220,    267,    313,
    392,    977,   1954,   3126,   3907,  11720,  19532,  31251
};

inline constexpr std::array<uint8_t, 16> SUSTAIN_LEVELS = {
  0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
  0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
};

struct ADSREnvelope {
    enum State : std::uint8_t { IDLE, ATTACK, DECAY, SUSTAIN, RELEASE };
    State state = IDLE;
    uint8_t level = 0;

    uint16_t rateCounter = 0;
    uint16_t ratePeriod = 0;
    uint8_t exponentialCounter = 0;
    uint8_t exponentialCounterPeriod = 1;
    bool holdZero = true;
    bool gate = false;

    uint8_t attackRate = 0;
    uint8_t decayRate = 0;
    uint8_t sustainLevel = 0;
    uint8_t releaseRate = 0;

    uint8_t targetAttackRate = 0;
    uint8_t targetDecayRate = 0;
    uint8_t targetSustainLevel = 0;
    uint8_t targetReleaseRate = 0;

    inline void ClockRateCounter() noexcept {
        if ((++rateCounter & 0x8000) != 0) [[unlikely]] {
            ++rateCounter &= 0x7FFF;
        }

        if (rateCounter != ratePeriod) [[likely]] {
            return;
        }

        StepEnvelope();
    }

    inline void Update(bool newGate) noexcept {
        if (gate != newGate) [[unlikely]] {
            HandleGateChange(newGate);
        }
        ClockRateCounter();
    }

    constexpr void Reset() noexcept {
        state = RELEASE;
        level = 0;
        rateCounter = 0;
        ratePeriod = RATE_COUNTER_PERIODS[0];
        exponentialCounter = 0;
        exponentialCounterPeriod = 1;
        holdZero = true;
        gate = false;
        attackRate = 0;
        decayRate = 0;
        sustainLevel = 0;
        releaseRate = 0;
        targetAttackRate = 0;
        targetDecayRate = 0;
        targetSustainLevel = 0;
        targetReleaseRate = 0;
    }

    constexpr void SetTargetRates(uint8_t attackDecay, uint8_t sustainRelease) noexcept {
        targetAttackRate = static_cast<uint8_t>((attackDecay >> 4U) & 0x0FU);
        targetDecayRate = static_cast<uint8_t>(attackDecay & 0x0FU);
        targetSustainLevel = static_cast<uint8_t>((sustainRelease >> 4U) & 0x0FU);
        targetReleaseRate = static_cast<uint8_t>(sustainRelease & 0x0FU);
    }

    constexpr void AdvanceDormant(uint64_t elapsed) noexcept {
        rateCounter = ComputeNextRateCounter(elapsed);
    }

    [[nodiscard]] constexpr bool IsSilent() const noexcept { return holdZero && level == 0; }

    [[nodiscard]] constexpr bool IsHardRestartTarget() const noexcept {
        return targetAttackRate == 0 && targetDecayRate == 0 &&
               targetSustainLevel == 0 && targetReleaseRate == 0;
    }

    [[nodiscard]] constexpr uint16_t ComputeNextRateCounter(uint64_t elapsed) const noexcept {
        return (ratePeriod > 0 && elapsed > 0)
                   ? static_cast<uint16_t>((static_cast<uint64_t>(rateCounter) + elapsed) % ratePeriod)
                   : rateCounter;
    }

    bool SaveState(std::ostream& out, uint64_t dormantElapsed = 0) const;
    bool LoadState(std::istream& inStream);

   private:
    inline void LatchActiveRate() noexcept {
        attackRate = targetAttackRate;
        decayRate = targetDecayRate;
        sustainLevel = targetSustainLevel;
        releaseRate = targetReleaseRate;
    }

    void HandleGateChange(bool newGate) noexcept;
    void StepEnvelope() noexcept;
};

}  // namespace Hardware
