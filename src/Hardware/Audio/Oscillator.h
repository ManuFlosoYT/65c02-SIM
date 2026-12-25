#pragma once

#include <cstdint>
#include <iosfwd>
#include <span>

#include "Hardware/Audio/ADSREnvelope.h"
#include "Hardware/Audio/ADSRBugMonitor.h"
#include "Hardware/Audio/SIDFilter.h"
#include "Hardware/Audio/SIDWaveTables.h"

namespace Hardware {

struct Oscillator {
    uint32_t accumulator = 0;
    uint32_t frequency = 0;
    uint32_t noiseShift = 0x7FFFF8;
    uint16_t pulseWidth = 0;
    uint16_t oscOutput = 0;
    uint16_t cachedNoiseOutput = 0xFF0;
    uint8_t control = 0;

    ADSREnvelope env;
    const ADSRBugMonitor* adsrBugMonitor = nullptr;

    [[nodiscard]] uint64_t GetADSRDelayBugClock() const noexcept {
        return adsrBugMonitor != nullptr ? adsrBugMonitor->GetADSRDelayBugClock() : 0ULL;
    }

    constexpr void Reset() noexcept {
        accumulator = 0;
        frequency = 0;
        pulseWidth = 0;
        control = 0;
        noiseShift = 0x7FFFF8;
        cachedNoiseOutput = ExtractNoiseOutput(0x7FFFF8);
        env.Reset();
        oscOutput = 0;
    }

    [[nodiscard]] constexpr bool IsSilent() const noexcept {
        return frequency == 0 && (control & 0x01U) == 0 && env.IsSilent();
    }

    inline bool ApplyVoiceRegisters(std::span<const uint8_t, 7> voiceRegs, std::size_t localReg) noexcept {
        frequency = static_cast<uint32_t>(voiceRegs[0]) | (static_cast<uint32_t>(voiceRegs[1]) << 8U);
        pulseWidth = static_cast<uint16_t>(voiceRegs[2]) |
                     (static_cast<uint16_t>(voiceRegs[3] & 0x0FU) << 8U);
        control = voiceRegs[4];
        env.SetTargetRates(voiceRegs[5], voiceRegs[6]);
        return (localReg == 5U || localReg == 6U) && voiceRegs[5] == 0U && voiceRegs[6] == 0U &&
               (control & 0x01U) == 0U;
    }

    static constexpr uint16_t ExtractNoiseOutput(uint32_t shift) noexcept {
        return static_cast<uint16_t>((
            ((shift & 0x400000U) >> 11U) |
            ((shift & 0x100000U) >> 10U) |
            ((shift & 0x010000U) >> 7U)  |
            ((shift & 0x002000U) >> 5U)  |
            ((shift & 0x000800U) >> 4U)  |
            ((shift & 0x000080U) >> 1U)  |
            ((shift & 0x000010U) << 1U)  |
            ((shift & 0x000004U) << 2U)
        ) & 0xFFFU);
    }

    template <SIDModel Model>
    inline void Next(const Oscillator& prevOsc) noexcept {
        if ((control & 0x08U) != 0U) [[unlikely]] {
            accumulator = 0;
            noiseShift = 0x7FFFF8;
            cachedNoiseOutput = 0xFF0;
            oscOutput = 0;
            return;
        }

        const uint32_t prevAcc = accumulator;
        accumulator = (accumulator + frequency) & 0xFFFFFFU;

        if ((control & 0x02U) != 0U && prevOsc.accumulator < prevOsc.frequency) [[unlikely]] {
            accumulator = 0;
        }

        const uint8_t waveControl = (control >> 4U) & 0x0FU;
        uint16_t out = 0;

        switch (waveControl) {
            case 0x00:
                oscOutput = 0;
                return;
            case 0x01: {
                const uint32_t ringMask = (control & 0x04U) != 0U ? 0x800000U : 0U;
                const uint32_t msb = (accumulator ^ (prevOsc.accumulator & ringMask)) & 0x800000U;
                out = static_cast<uint16_t>(((accumulator ^ (msb != 0U ? 0xFFFFFFU : 0U)) >> 11U) & 0xFFFU);
                break;
            }
            case 0x02: {
                const uint32_t ringMask = (control & 0x04U) != 0U ? 0x800000U : 0U;
                out = static_cast<uint16_t>((accumulator ^ (~prevOsc.accumulator & ringMask)) >> 12U);
                break;
            }
            case 0x03: {
                const uint32_t ringMask = (control & 0x04U) != 0U ? 0x800000U : 0U;
                const uint16_t ix = static_cast<uint16_t>((accumulator ^ (~prevOsc.accumulator & ringMask)) >> 12U);
                if constexpr (Model == SIDModel::MOS6581) {
                    out = static_cast<uint16_t>(wave6581__ST[ix]) << 4U;
                } else {
                    const uint32_t msb = (accumulator ^ (prevOsc.accumulator & ringMask)) & 0x800000U;
                    const uint16_t tri = static_cast<uint16_t>(((accumulator ^ (msb != 0U ? 0xFFFFFFU : 0U)) >> 11U) & 0xFFFU);
                    out = tri & ix;
                }
                break;
            }
            case 0x04:
                out = ((accumulator >> 12U) >= pulseWidth) ? 0xFFFU : 0U;
                break;
            case 0x05: {
                if ((accumulator >> 12U) >= pulseWidth) {
                    const uint32_t ringMask = (control & 0x04U) != 0U ? 0x800000U : 0U;
                    if constexpr (Model == SIDModel::MOS6581) {
                        const uint16_t ix = static_cast<uint16_t>((accumulator ^ (~prevOsc.accumulator & ringMask)) >> 12U);
                        out = static_cast<uint16_t>(wave6581_P_T[ix]) << 4U;
                    } else {
                        const uint32_t msb = (accumulator ^ (prevOsc.accumulator & ringMask)) & 0x800000U;
                        out = static_cast<uint16_t>(((accumulator ^ (msb != 0U ? 0xFFFFFFU : 0U)) >> 11U) & 0xFFFU);
                    }
                }
                break;
            }
            case 0x06: {
                if ((accumulator >> 12U) >= pulseWidth) {
                    const uint32_t ringMask = (control & 0x04U) != 0U ? 0x800000U : 0U;
                    const uint16_t ix = static_cast<uint16_t>((accumulator ^ (~prevOsc.accumulator & ringMask)) >> 12U);
                    if constexpr (Model == SIDModel::MOS6581) {
                        out = static_cast<uint16_t>(wave6581_PS_[ix]) << 4U;
                    } else {
                        out = ix;
                    }
                }
                break;
            }
            case 0x07: {
                if ((accumulator >> 12U) >= pulseWidth) {
                    const uint32_t ringMask = (control & 0x04U) != 0U ? 0x800000U : 0U;
                    const uint16_t ix = static_cast<uint16_t>((accumulator ^ (~prevOsc.accumulator & ringMask)) >> 12U);
                    if constexpr (Model == SIDModel::MOS6581) {
                        out = static_cast<uint16_t>(wave6581_PST[ix]) << 4U;
                    } else {
                        const uint32_t msb = (accumulator ^ (prevOsc.accumulator & ringMask)) & 0x800000U;
                        const uint16_t tri = static_cast<uint16_t>(((accumulator ^ (msb != 0U ? 0xFFFFFFU : 0U)) >> 11U) & 0xFFFU);
                        out = tri & ix;
                    }
                }
                break;
            }
            case 0x08:
                if ((accumulator & 0x80000U) != (prevAcc & 0x80000U)) [[unlikely]] {
                    const uint32_t bit = ((noiseShift >> 22U) ^ (noiseShift >> 17U)) & 1U;
                    noiseShift = ((noiseShift << 1U) & 0x7FFFFFU) | bit;
                    cachedNoiseOutput = ExtractNoiseOutput(noiseShift);
                }
                out = cachedNoiseOutput;
                break;
            default:
                if ((accumulator & 0x80000U) != (prevAcc & 0x80000U)) [[unlikely]] {
                    const uint32_t bit = ((noiseShift >> 22U) ^ (noiseShift >> 17U)) & 1U;
                    noiseShift = ((noiseShift << 1U) & 0x7FFFFFU) | bit;
                    cachedNoiseOutput = ExtractNoiseOutput(noiseShift);
                }
                if constexpr (Model == SIDModel::MOS8580) {
                    out = cachedNoiseOutput;
                }
                break;
        }

        oscOutput = out;
    }

    bool SaveState(std::ostream& out, uint64_t dormantElapsed = 0) const;
    bool LoadState(std::istream& inStream);
};

}  // namespace Hardware
