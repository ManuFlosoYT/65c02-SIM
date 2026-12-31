#pragma once

#include <type_traits>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/MemoryMap.h"

namespace Hardware {

struct CPURegisters {
    Word PC{};
    Word SP{};

    Byte A{};
    Byte X{};
    Byte Y{};

    Byte C{0};
    Byte Z{0};
    Byte I{0};
    Byte D{0};
    Byte B{0};
    Byte V{0};
    Byte N{0};

    constexpr void Reset() noexcept {
        PC = kVectorReset;
        SP = static_cast<Word>(kStackBase | kStackInitialSP);
        A = 0;
        X = 0;
        Y = 0;
        C = 0;
        Z = 0;
        I = 0;
        D = 0;
        B = 0;
        V = 0;
        N = 0;
    }

    [[nodiscard]] constexpr Byte GetStatus() const noexcept {
        return static_cast<Byte>(
            (C & 1U) |
            ((Z & 1U) << 1) |
            ((I & 1U) << 2) |
            ((D & 1U) << 3) |
            ((B & 1U) << 4) |
            (1U << 5) |
            ((V & 1U) << 6) |
            ((N & 1U) << 7));
    }

    constexpr void SetStatus(Byte status) noexcept {
        C = status & 0x01U;
        Z = (status >> 1) & 0x01U;
        I = (status >> 2) & 0x01U;
        D = (status >> 3) & 0x01U;
        B = (status >> 4) & 0x01U;
        V = (status >> 6) & 0x01U;
        N = (status >> 7) & 0x01U;
    }

    constexpr void UpdateZN(Byte value) noexcept {
        Z = static_cast<Byte>(value == 0);
        N = static_cast<Byte>(value >> 7U);
    }
};

static_assert(sizeof(CPURegisters) == 14);
static_assert(std::is_standard_layout_v<CPURegisters>);
static_assert(std::is_trivially_copyable_v<CPURegisters>);

}  // namespace Hardware
