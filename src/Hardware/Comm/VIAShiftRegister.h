#pragma once

#include <bit>
#include <cstdint>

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

    constexpr void Clock() noexcept {
    }

    struct ShiftResult {
        bool cb1PulsePending = false;
        bool cb2Updated = false;
        bool cb2Out = true;
        bool interruptTriggered = false;
    };

    constexpr ShiftResult Clock(Byte acr, bool timer2_underflowed, bool cb2_in) noexcept {
        ShiftResult res;
        if (!sr_active) {
            return res;
        }

        Byte sr_mode = (acr >> 2) & 0x07;
        if (sr_mode == 0) {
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
            if ((sr_mode & 0x04) != 0) {
                sr_out_cb2 = (sr & 0x80) != 0;
                res.cb2Updated = true;
                res.cb2Out = sr_out_cb2;
                sr = std::rotl(sr, 1);
            } else {
                sr = static_cast<Byte>((sr << 1) | (cb2_in ? 1 : 0));
            }

            sr_cnt++;
            if (sr_cnt == 8) {
                res.interruptTriggered = true;
                if (sr_mode != 4) {
                    sr_active = false;
                }
                sr_cnt = 0;
            }
        }
        return res;
    }

    constexpr ShiftResult ShiftExternalCB1(Byte acr, bool cb2_in) noexcept {
        ShiftResult res;
        if (!sr_active) {
            return res;
        }

        Byte sr_mode = (acr >> 2) & 0x07;
        if (sr_mode == 3 || sr_mode == 7) {
            if (sr_mode == 7) {
                sr_out_cb2 = (sr & 0x80) != 0;
                res.cb2Updated = true;
                res.cb2Out = sr_out_cb2;
                sr = std::rotl(sr, 1);
            } else {
                sr = static_cast<Byte>((sr << 1) | (cb2_in ? 1 : 0));
            }

            sr_cnt++;
            if (sr_cnt == 8) {
                res.interruptTriggered = true;
                sr_active = false;
                sr_cnt = 0;
            }
        }
        return res;
    }
};

}  // namespace Hardware
