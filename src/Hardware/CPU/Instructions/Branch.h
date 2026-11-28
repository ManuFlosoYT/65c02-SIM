#pragma once

namespace Hardware {
class CPU;
class Bus;
}  // namespace Hardware

namespace Hardware::Instructions {

class BCC {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BCS {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BEQ {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BNE {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BMI {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BPL {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BVC {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BVS {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

class BRA {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus);
};

}  // namespace Hardware::Instructions

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"

namespace Hardware::Instructions {

template <bool Debug>
inline void TakeBranch(CPU& cpu, Bus& bus, int8_t dir) {
    const Word oldPC = cpu.PC;
    const Word target = static_cast<Word>(oldPC + dir);
    cpu.remainingCycles++;
    cpu.AddPageCrossPenalty<Debug>(oldPC, target);
    cpu.PC = target;
    if (((oldPC ^ target) & 0xFF00U) != 0U) [[unlikely]] {
        cpu.UpdatePagePtr(bus);
    }
}

template <bool Debug>
inline void BCC::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.C == 0) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BCS::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.C == 1) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BEQ::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.Z == 1) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BNE::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.Z == 0) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BMI::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.N == 1) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BPL::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.N == 0) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BVC::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.V == 0) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BVS::Execute(CPU& cpu, Bus& bus) {
    const auto dir = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    if (cpu.V == 1) {
        TakeBranch<Debug>(cpu, bus, dir);
    }
}

template <bool Debug>
inline void BRA::Execute(CPU& cpu, Bus& bus) {
    const auto offset = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    const Word oldPC = cpu.PC;
    const Word target = static_cast<Word>(oldPC + offset);
    cpu.AddPageCrossPenalty<Debug>(oldPC, target);
    cpu.PC = target;
    if (((oldPC ^ target) & 0xFF00U) != 0U) [[unlikely]] {
        cpu.UpdatePagePtr(bus);
    }
}

}  // namespace Hardware::Instructions

