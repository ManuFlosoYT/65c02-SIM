#pragma once

#include <cstdint>

#include "Hardware/Comm/VIAConstants.h"

namespace Hardware {

using Byte = uint8_t;
using Word = uint16_t;

struct VIATimer1 {
    Word t1c = 0xFFFF;
    Word t1l = 0xFFFF;
    Byte t1l_l = 0;
    Byte t1l_h = 0;
    bool t1Active = false;
    bool t1_pb7_output = true;

    constexpr void Reset() noexcept {
        t1c = 0xFFFF;
        t1l = 0xFFFF;
        t1l_l = 0;
        t1l_h = 0;
        t1Active = false;
        t1_pb7_output = true;
    }

    [[nodiscard]] constexpr Byte ReadLow() const noexcept { return static_cast<Byte>(t1c & 0xFF); }
    [[nodiscard]] constexpr Byte ReadHigh() const noexcept { return static_cast<Byte>(t1c >> 8); }
    [[nodiscard]] constexpr Byte ReadLatchLow() const noexcept { return t1l_l; }
    [[nodiscard]] constexpr Byte ReadLatchHigh() const noexcept { return t1l_h; }

    constexpr void WriteLow(Byte data) noexcept {
        t1l_l = data;
        t1l = (t1l & 0xFF00) | data;
    }

    constexpr void WriteHigh(Byte data) noexcept {
        t1l_h = data;
        t1l = (static_cast<Word>(data) << 8) | t1l_l;
        t1c = t1l;
        t1Active = true;
        t1_pb7_output = false;
    }

    constexpr void WriteCounterLow(Byte data) noexcept {
        WriteLow(data);
    }

    constexpr void WriteCounterHigh(Byte data) noexcept {
        WriteHigh(data);
    }

    constexpr void WriteLatchLow(Byte data) noexcept {
        WriteLow(data);
    }

    constexpr void WriteLatchHigh(Byte data) noexcept {
        t1l_h = data;
        t1l = (static_cast<Word>(data) << 8) | t1l_l;
    }

    struct TickResult {
        bool underflow = false;
        bool interruptTriggered = false;
        bool pb7Toggled = false;
    };

    constexpr TickResult Clock(Byte acr) noexcept {
        t1c--;
        if (t1c == 0xFFFF) [[unlikely]] {
            t1c = t1l;
            bool irq = false;
            if (t1Active) {
                irq = true;
                if ((acr & VIAConstants::kAcrT1Continuous) == 0U) {
                    t1Active = false;
                }
            }

            bool pb7Changed = false;
            if ((acr & VIAConstants::kAcrT1Pb7Out) != 0U) {
                if ((acr & VIAConstants::kAcrT1Continuous) == 0U) {
                    t1_pb7_output = true;
                } else {
                    t1_pb7_output = !t1_pb7_output;
                }
                pb7Changed = true;
            }
            return {true, irq, pb7Changed};
        }
        return {false, false, false};
    }
};

}  // namespace Hardware
