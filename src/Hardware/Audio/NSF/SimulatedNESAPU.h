#pragma once

#include "Hardware/Audio/NSFRunner.h"

#include <array>
#include <cstdint>

namespace Hardware::NSF {

struct PulseChannelState {
    uint8_t duty = 0;
    bool lengthHalt = false;
    bool constantVolume = false;
    uint8_t volumeOrPeriod = 0;
    bool sweepEnabled = false;
    uint8_t sweepPeriod = 0;
    bool sweepNegate = true;
    uint8_t sweepShift = 0;
    bool sweepReload = false;
    uint8_t sweepDivider = 0;
    uint16_t timer = 0;
    uint8_t lengthCounter = 0;
    bool envStart = false;
    uint8_t envDecayLevel = 0;
    uint8_t envDivider = 0;
    bool enabled = true;
    bool wroteHighByte = false;

    [[nodiscard]] bool IsSweepMuted() const {
        if (timer < 8U) {
            return true;
        }
        if (sweepEnabled && sweepShift > 0U && !sweepNegate) {
            const uint16_t change = timer >> sweepShift;
            if (timer + change > 0x07FFU) {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] uint8_t EffectiveVolume() const {
        if (!enabled || lengthCounter == 0U || IsSweepMuted()) {
            return 0U;
        }
        return constantVolume ? volumeOrPeriod : envDecayLevel;
    }
};

struct TriangleChannelState {
    bool controlFlag = false;
    uint8_t linearReloadValue = 0;
    uint8_t linearCounter = 0;
    bool linearReload = false;
    uint16_t timer = 0;
    uint8_t lengthCounter = 0;
    bool enabled = true;
    bool wroteHighByte = false;

    [[nodiscard]] uint8_t EffectiveVolume() const {
        if (!enabled || lengthCounter == 0U || linearCounter == 0U || timer < 2U || timer > 0x07FFU) {
            return 0U;
        }
        return 15U;
    }
};

struct NoiseChannelState {
    bool lengthHalt = false;
    bool constantVolume = false;
    uint8_t volumeOrPeriod = 0;
    uint8_t mode = 0;
    uint8_t periodIdx = 0;
    uint8_t lengthCounter = 0;
    bool envStart = false;
    uint8_t envDecayLevel = 0;
    uint8_t envDivider = 0;
    bool enabled = true;
    bool wroteHighByte = false;

    [[nodiscard]] uint8_t EffectiveVolume() const {
        if (!enabled || lengthCounter == 0U) {
            return 0U;
        }
        return constantVolume ? volumeOrPeriod : envDecayLevel;
    }
};

class SimulatedNESAPU {
public:
    void Reset();
    void BeginFrame();
    [[nodiscard]] uint8_t ReadStatus() const;
    void WriteRegister(uint16_t addr, uint8_t val);
    [[nodiscard]] std::array<NSFChannelFrameState, 4> EvaluateFrameState(
        const std::array<NSFChannelFrameState, 4>& prev, bool isFirstFrame) const;
    void StepFrameSequencer();
    [[nodiscard]] bool DidWriteAnyRegisterThisFrame() const noexcept { return wroteAnyRegisterThisFrame_; }

private:
    std::array<PulseChannelState, 2> pulse_{};
    TriangleChannelState triangle_{};
    NoiseChannelState noise_{};
    bool wroteAnyRegisterThisFrame_ = false;
};

}  // namespace Hardware::NSF
