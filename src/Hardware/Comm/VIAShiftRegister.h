#pragma once

#include <bit>
#include <cstdint>

#include "Hardware/Comm/VIAConstants.h"

namespace Hardware {

using Byte = uint8_t;

struct VIAShiftRegister {
    Byte sr = 0;
    Byte sr_cnt = 0;
    bool sr_active = false;
    bool sr_out_cb2 = true;

    constexpr void Reset() noexcept {
        sr = 0;
        sr_cnt = 0;
        sr_active = false;
        sr_out_cb2 = true;
    }

    constexpr Byte Read() noexcept {
        sr_active = true;
        sr_cnt = 0;
        return sr;
    }

    constexpr void Write(Byte data) noexcept {
        sr = data;
        sr_active = true;
        sr_cnt = 0;
    }

    struct ShiftResult {
        bool cb1PulsePending = false;
        bool cb2Updated = false;
        bool cb2Out = true;
        bool interruptTriggered = false;
    };

    constexpr void ShiftBit(bool shiftOut, bool keepActive, bool cb2In, ShiftResult& res) noexcept {
        if (shiftOut) {
            sr_out_cb2 = (sr & 0x80U) != 0U;
            res.cb2Updated = true;
            res.cb2Out = sr_out_cb2;
            sr = std::rotl(sr, 1);
        } else {
            sr = static_cast<Byte>((sr << 1U) | (cb2In ? 1U : 0U));
        }

        sr_cnt++;
        if (sr_cnt == 8U) {
            res.interruptTriggered = true;
            if (!keepActive) {
                sr_active = false;
            }
            sr_cnt = 0U;
        }
    }

    constexpr ShiftResult Clock(Byte acr, bool timer2_underflowed, bool cb2_in) noexcept {
        ShiftResult res;
        if (!sr_active) {
            return res;
        }

        const Byte sr_mode = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
        if (sr_mode == 0U) {
            return res;
        }

        bool shift = false;
        switch (sr_mode) {
            case 1:
            case 4:
            case 5:
                if (timer2_underflowed) {
                    res.cb1PulsePending = true;
                    shift = true;
                }
                break;
            case 2:
            case 6:
                res.cb1PulsePending = true;
                shift = true;
                break;
            case 3:
            case 7:
                break;
            default:
                break;
        }

        if (shift) {
            ShiftBit((sr_mode & 0x04U) != 0U, sr_mode == 4U, cb2_in, res);
        }
        return res;
    }

    constexpr ShiftResult ShiftExternalCB1(Byte acr, bool cb2_in) noexcept {
        ShiftResult res;
        if (!sr_active) {
            return res;
        }

        const Byte sr_mode = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
        if (sr_mode == 3U || sr_mode == 7U) {
            ShiftBit(sr_mode == 7U, false, cb2_in, res);
        }
        return res;
    }
};

}  // namespace Hardware
