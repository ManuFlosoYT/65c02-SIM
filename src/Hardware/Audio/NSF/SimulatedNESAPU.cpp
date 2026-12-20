#include "Hardware/Audio/NSF/SimulatedNESAPU.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Hardware::NSF {

namespace {

constexpr std::array<uint8_t, 32> kLengthTable = {10, 254, 20,  2,  40, 4,  80, 6,  160, 8,  60, 10, 14, 12, 26, 14,
                                                  12, 16,  24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30};

}  // namespace

void SimulatedNESAPU::Reset() {
    pulse_ = {};
    triangle_ = {};
    noise_ = {};
    wroteAnyRegisterThisFrame_ = false;
}

void SimulatedNESAPU::BeginFrame() {
    wroteAnyRegisterThisFrame_ = false;
    pulse_[0].wroteHighByte = false;
    pulse_[1].wroteHighByte = false;
    triangle_.wroteHighByte = false;
    noise_.wroteHighByte = false;
}

uint8_t SimulatedNESAPU::ReadStatus() const {
    uint8_t status = 0U;
    if (pulse_[0].lengthCounter > 0U) {
        status |= 0x01U;
    }
    if (pulse_[1].lengthCounter > 0U) {
        status |= 0x02U;
    }
    if (triangle_.lengthCounter > 0U) {
        status |= 0x04U;
    }
    if (noise_.lengthCounter > 0U) {
        status |= 0x08U;
    }
    return status;
}

void SimulatedNESAPU::WriteRegister(uint16_t addr, uint8_t val) {
    wroteAnyRegisterThisFrame_ = true;
    switch (addr) {
        case 0x4000U:
        case 0x4004U: {
            auto& p = pulse_[(addr == 0x4000U) ? 0U : 1U];
            p.duty = (val >> 6U) & 0x03U;
            p.lengthHalt = (val & 0x20U) != 0U;
            p.constantVolume = (val & 0x10U) != 0U;
            p.volumeOrPeriod = val & 0x0FU;
            break;
        }
        case 0x4001U:
        case 0x4005U: {
            auto& p = pulse_[(addr == 0x4001U) ? 0U : 1U];
            p.sweepEnabled = (val & 0x80U) != 0U;
            p.sweepPeriod = (val >> 4U) & 0x07U;
            p.sweepNegate = (val & 0x08U) != 0U;
            p.sweepShift = val & 0x07U;
            p.sweepReload = true;
            break;
        }
        case 0x4002U:
        case 0x4006U: {
            auto& p = pulse_[(addr == 0x4002U) ? 0U : 1U];
            p.timer = static_cast<uint16_t>((p.timer & 0x0700U) | val);
            break;
        }
        case 0x4003U:
        case 0x4007U: {
            auto& p = pulse_[(addr == 0x4003U) ? 0U : 1U];
            p.timer = static_cast<uint16_t>((p.timer & 0x00FFU) | (static_cast<uint16_t>(val & 0x07U) << 8U));
            if (p.enabled) {
                p.lengthCounter = kLengthTable[(val >> 3U) & 0x1FU];
            }
            p.envDecayLevel = 15U;
            p.envDivider = p.volumeOrPeriod;
            p.envStart = false;
            p.wroteHighByte = true;
            break;
        }
        case 0x4008U:
            triangle_.controlFlag = (val & 0x80U) != 0U;
            triangle_.linearReloadValue = val & 0x7FU;
            if (triangle_.linearReload) {
                triangle_.linearCounter = triangle_.linearReloadValue;
            }
            break;
        case 0x400AU:
            triangle_.timer = static_cast<uint16_t>((triangle_.timer & 0x0700U) | val);
            break;
        case 0x400BU:
            triangle_.timer =
                static_cast<uint16_t>((triangle_.timer & 0x00FFU) | (static_cast<uint16_t>(val & 0x07U) << 8U));
            if (triangle_.enabled) {
                triangle_.lengthCounter = kLengthTable[(val >> 3U) & 0x1FU];
            }
            triangle_.linearReload = true;
            triangle_.linearCounter = triangle_.linearReloadValue;
            triangle_.wroteHighByte = true;
            break;
        case 0x400CU:
            noise_.lengthHalt = (val & 0x20U) != 0U;
            noise_.constantVolume = (val & 0x10U) != 0U;
            noise_.volumeOrPeriod = val & 0x0FU;
            break;
        case 0x400EU:
            noise_.mode = (val >> 7U) & 0x01U;
            noise_.periodIdx = val & 0x0FU;
            break;
        case 0x400FU:
            if (noise_.enabled) {
                noise_.lengthCounter = kLengthTable[(val >> 3U) & 0x1FU];
            }
            noise_.envDecayLevel = 15U;
            noise_.envDivider = noise_.volumeOrPeriod;
            noise_.envStart = false;
            noise_.wroteHighByte = true;
            break;
        case 0x4015U:
            pulse_[0].enabled = (val & 0x01U) != 0U;
            if (!pulse_[0].enabled) {
                pulse_[0].lengthCounter = 0U;
            }
            pulse_[1].enabled = (val & 0x02U) != 0U;
            if (!pulse_[1].enabled) {
                pulse_[1].lengthCounter = 0U;
            }
            triangle_.enabled = (val & 0x04U) != 0U;
            if (!triangle_.enabled) {
                triangle_.lengthCounter = 0U;
            }
            noise_.enabled = (val & 0x08U) != 0U;
            if (!noise_.enabled) {
                noise_.lengthCounter = 0U;
            }
            break;
        default:
            break;
    }
}

std::array<NSFChannelFrameState, 4> SimulatedNESAPU::EvaluateFrameState(
    const std::array<NSFChannelFrameState, 4>& prev, bool isFirstFrame) const {
    std::array<NSFChannelFrameState, 4> out{};

    for (size_t i = 0; i < 2U; ++i) {
        const auto& p = pulse_[i];
        const uint8_t vol = p.EffectiveVolume();
        if (vol > 0U) {
            bool retrig = false;
            if (isFirstFrame || prev[i].volume == 0U) {
                retrig = true;
            } else if (!p.constantVolume) {
                retrig = p.wroteHighByte;
            } else if (vol >= prev[i].volume + 3U || (p.wroteHighByte && p.timer == prev[i].period)) {
                retrig = true;
            }
            out[i] = NSFChannelFrameState{
                .volume = vol,
                .period = p.timer,
                .duty = p.duty,
                .retrigger = retrig,
            };
        }
    }

    const uint8_t triVol = triangle_.EffectiveVolume();
    if (triVol > 0U) {
        const bool retrig = isFirstFrame || prev[2].volume == 0U;
        out[2] = NSFChannelFrameState{
            .volume = triVol,
            .period = triangle_.timer,
            .duty = 0U,
            .retrigger = retrig,
        };
    }

    const uint8_t noiseVol = noise_.EffectiveVolume();
    if (noiseVol > 0U) {
        bool retrig = false;
        if (isFirstFrame || prev[3].volume == 0U) {
            retrig = true;
        } else if (!noise_.constantVolume) {
            retrig = noise_.wroteHighByte;
        } else if (noiseVol >= prev[3].volume + 2U) {
            retrig = true;
        }
        out[3] = NSFChannelFrameState{
            .volume = noiseVol,
            .period = noise_.periodIdx,
            .duty = noise_.mode,
            .retrigger = retrig,
        };
    }

    return out;
}

void SimulatedNESAPU::StepFrameSequencer() {
    for (int subStep = 0; subStep < 4; ++subStep) {
        for (auto& p : pulse_) {
            if (p.envStart) {
                p.envStart = false;
                p.envDecayLevel = 15U;
                p.envDivider = p.volumeOrPeriod;
            } else if (p.envDivider == 0U) {
                p.envDivider = p.volumeOrPeriod;
                if (p.envDecayLevel > 0U) {
                    --p.envDecayLevel;
                } else if (p.lengthHalt) {
                    p.envDecayLevel = 15U;
                }
            } else {
                --p.envDivider;
            }
        }

        if (noise_.envStart) {
            noise_.envStart = false;
            noise_.envDecayLevel = 15U;
            noise_.envDivider = noise_.volumeOrPeriod;
        } else if (noise_.envDivider == 0U) {
            noise_.envDivider = noise_.volumeOrPeriod;
            if (noise_.envDecayLevel > 0U) {
                --noise_.envDecayLevel;
            } else if (noise_.lengthHalt) {
                noise_.envDecayLevel = 15U;
            }
        } else {
            --noise_.envDivider;
        }

        if (triangle_.linearReload) {
            triangle_.linearCounter = triangle_.linearReloadValue;
        } else if (triangle_.linearCounter > 0U) {
            --triangle_.linearCounter;
        }
        if (!triangle_.controlFlag) {
            triangle_.linearReload = false;
        }

        if (subStep == 1 || subStep == 3) {
            for (size_t i = 0; i < 2U; ++i) {
                auto& p = pulse_[i];
                if (!p.lengthHalt && p.lengthCounter > 0U) {
                    --p.lengthCounter;
                }
                if (p.sweepDivider == 0U && p.sweepEnabled && p.sweepShift > 0U && !p.IsSweepMuted()) {
                    const uint16_t change = p.timer >> p.sweepShift;
                    if (p.sweepNegate) {
                        const uint16_t sub = change + ((i == 0U) ? 1U : 0U);
                        p.timer = (p.timer > sub) ? static_cast<uint16_t>(p.timer - sub) : 0U;
                    } else {
                        p.timer = static_cast<uint16_t>(p.timer + change);
                    }
                }
                if (p.sweepDivider == 0U || p.sweepReload) {
                    p.sweepDivider = p.sweepPeriod;
                    p.sweepReload = false;
                } else {
                    --p.sweepDivider;
                }
            }

            if (!triangle_.controlFlag && triangle_.lengthCounter > 0U) {
                --triangle_.lengthCounter;
            }
            if (!noise_.lengthHalt && noise_.lengthCounter > 0U) {
                --noise_.lengthCounter;
            }
        }
    }
}

}  // namespace Hardware::NSF
