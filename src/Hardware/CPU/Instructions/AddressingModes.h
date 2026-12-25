#pragma once

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"

namespace Hardware::Instructions::Addressing {

template <bool Debug>
[[nodiscard]] [[gnu::always_inline]] inline Byte ZP(CPU& cpu, Bus& bus) {
    return cpu.FetchByte<Debug>(bus);
}

template <bool Debug>
[[nodiscard]] [[gnu::always_inline]] inline Byte ZPX(CPU& cpu, Bus& bus) {
    return static_cast<Byte>(cpu.FetchByte<Debug>(bus) + cpu.X);
}

template <bool Debug>
[[nodiscard]] [[gnu::always_inline]] inline Byte ZPY(CPU& cpu, Bus& bus) {
    return static_cast<Byte>(cpu.FetchByte<Debug>(bus) + cpu.Y);
}

template <bool Debug>
[[nodiscard]] [[gnu::always_inline]] inline Word ABS(CPU& cpu, Bus& bus) {
    return cpu.FetchWord<Debug>(bus);
}

template <bool Debug, bool PageCrossPenalty = false>
[[nodiscard]] [[gnu::always_inline]] inline Word ABSX(CPU& cpu, Bus& bus) {
    const Word base = cpu.FetchWord<Debug>(bus);
    const Word eff = static_cast<Word>(base + cpu.X);
    if constexpr (PageCrossPenalty) {
        cpu.AddPageCrossPenalty<Debug>(base, eff);
    }
    return eff;
}

template <bool Debug, bool PageCrossPenalty = false>
[[nodiscard]] [[gnu::always_inline]] inline Word ABSY(CPU& cpu, Bus& bus) {
    const Word base = cpu.FetchWord<Debug>(bus);
    const Word eff = static_cast<Word>(base + cpu.Y);
    if constexpr (PageCrossPenalty) {
        cpu.AddPageCrossPenalty<Debug>(base, eff);
    }
    return eff;
}

template <bool Debug>
[[nodiscard]] [[gnu::always_inline]] inline Word INDX(CPU& cpu, Bus& bus) {
    const Byte ptr = static_cast<Byte>(cpu.FetchByte<Debug>(bus) + cpu.X);
    return cpu.ReadWordZP<Debug>(ptr, bus);
}

template <bool Debug, bool PageCrossPenalty = false>
[[nodiscard]] [[gnu::always_inline]] inline Word INDY(CPU& cpu, Bus& bus) {
    const Byte ptr = cpu.FetchByte<Debug>(bus);
    const Word base = cpu.ReadWordZP<Debug>(ptr, bus);
    const Word eff = static_cast<Word>(base + cpu.Y);
    if constexpr (PageCrossPenalty) {
        cpu.AddPageCrossPenalty<Debug>(base, eff);
    }
    return eff;
}

template <bool Debug>
[[nodiscard]] [[gnu::always_inline]] inline Word IND_ZP(CPU& cpu, Bus& bus) {
    const Byte ptr = cpu.FetchByte<Debug>(bus);
    return cpu.ReadWordZP<Debug>(ptr, bus);
}

template <bool Debug, bool AddTakenCycle = true>
[[gnu::always_inline]] inline void BranchRelative(CPU& cpu, Bus& bus, int8_t offset) {
    const Word oldPC = cpu.PC;
    const Word target = static_cast<Word>(oldPC + offset);
    if constexpr (AddTakenCycle) {
        cpu.remainingCycles++;
    }
    cpu.AddPageCrossPenalty<Debug>(oldPC, target);
    cpu.PC = target;
    if (((oldPC ^ target) & 0xFF00U) != 0U) [[unlikely]] {
        cpu.RefreshPagePtr(bus);
    }
}

}  // namespace Hardware::Instructions::Addressing
