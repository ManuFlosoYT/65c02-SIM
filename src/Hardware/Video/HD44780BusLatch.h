#pragma once

#include <cstdint>

#include "Hardware/Core/ISerializable.h"

namespace Hardware {

using Byte = uint8_t;

struct LatchResult {
    bool ready = false;
    bool is_data = false;
    Byte value = 0;

    constexpr explicit operator bool() const noexcept { return ready; }
};

struct HD44780BusLatch {
    static constexpr Byte kDataNibbleMask = 0x0FU;
    static constexpr Byte kPinRS = 0x10U;
    static constexpr Byte kPinRW = 0x20U;
    static constexpr Byte kPinEnable = 0x40U;
    static constexpr Byte kInitFourBitNibble = 0x02U;

    Byte last_portb = 0;
    Byte current_high_nibble = 0;
    bool four_bit_mode = false;
    bool waiting_low_nibble = false;
    bool is_init = false;

    constexpr void Reset() noexcept {
        last_portb = 0;
        current_high_nibble = 0;
        four_bit_mode = false;
        waiting_low_nibble = false;
        is_init = false;
    }

    constexpr LatchResult ProcessPortB(Byte val) noexcept {
        Byte old_val = last_portb;
        last_portb = val;

        if ((old_val & ~val & kPinEnable) != 0U) {
            Byte data_nibble = val & kDataNibbleMask;
            bool regSelect = (val & kPinRS) != 0U;
            bool readWrite = (val & kPinRW) != 0U;

            if (readWrite) {
                return {};
            }

            if (!four_bit_mode) {
                if (!regSelect && data_nibble == kInitFourBitNibble) {
                    four_bit_mode = true;
                    waiting_low_nibble = false;
                    is_init = true;
                }
            } else {
                if (!waiting_low_nibble) {
                    current_high_nibble = data_nibble;
                    waiting_low_nibble = true;
                } else {
                    Byte low_nibble = data_nibble;
                    Byte full_byte = static_cast<Byte>((current_high_nibble << 4) | low_nibble);
                    waiting_low_nibble = false;

                    return LatchResult{
                        .ready = true,
                        .is_data = regSelect,
                        .value = full_byte
                    };
                }
            }
        }

        return {};
    }

    bool SaveState(std::ostream& out) const {
        ISerializable::Serialize(out, last_portb);
        ISerializable::Serialize(out, four_bit_mode);
        ISerializable::Serialize(out, waiting_low_nibble);
        ISerializable::Serialize(out, current_high_nibble);
        ISerializable::Serialize(out, last_portb);  // Legacy duplicate byte preserves savestate layout
        ISerializable::Serialize(out, is_init);
        return out.good();
    }

    bool LoadState(std::istream& inputStream) {
        Byte portbDataDiscard = 0;
        ISerializable::Deserialize(inputStream, portbDataDiscard);
        ISerializable::Deserialize(inputStream, four_bit_mode);
        ISerializable::Deserialize(inputStream, waiting_low_nibble);
        ISerializable::Deserialize(inputStream, current_high_nibble);
        ISerializable::Deserialize(inputStream, last_portb);
        ISerializable::Deserialize(inputStream, is_init);
        return inputStream.good();
    }
};

}  // namespace Hardware
