#pragma once

#include <cstdint>

#include "Hardware/Comm/VIAConstants.h"

namespace Hardware {

using Byte = uint8_t;
using Word = uint16_t;

struct VIATimer2 {
    Word t2c = 0xFFFF;
    Word t2l = 0xFFFF;
    bool t2_interrupt_armed = false;

    constexpr void Reset() noexcept {
        t2c = 0xFFFF;
        t2l = 0xFFFF;
        t2_interrupt_armed = false;
    }

    [[nodiscard]] constexpr Byte ReadLow() const noexcept { return static_cast<Byte>(t2c & 0xFF); }
    [[nodiscard]] constexpr Byte ReadHigh() const noexcept { return static_cast<Byte>(t2c >> 8); }

    constexpr void WriteLow(Byte data) noexcept {
        t2l = (t2l & 0xFF00) | data;
    }

    constexpr void WriteHigh(Byte data) noexcept {
        t2l = (static_cast<Word>(data) << 8) | (t2l & 0xFF);
        t2c = t2l;
        t2_interrupt_armed = true;
    }

    struct TickResult {
        bool underflow = false;
        bool interruptTriggered = false;
    };

    constexpr TickResult Clock(Byte acr) noexcept {
        if ((acr & VIAConstants::kAcrT2PulseCount) == 0U) {
            return PulsePB6(acr);
        }
        return {};
    }

    constexpr TickResult PulsePB6(Byte acr) noexcept {
        TickResult result;
        t2c--;
        if (t2c == 0xFFFF) [[unlikely]] {
            result.underflow = true;
            if (t2_interrupt_armed) {
                result.interruptTriggered = true;
                t2_interrupt_armed = false;
            }

            const Byte sr_mode = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
            if (((VIAConstants::kSrT2ReloadMask >> sr_mode) & 1U) != 0U) {
                t2c = t2l;
            }
        }
        return result;
    }
};

}  // namespace Hardware
