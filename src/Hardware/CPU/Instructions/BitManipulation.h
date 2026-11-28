#pragma once

#include "Hardware/CPU/Instructions/InstructionSet.h"

namespace Hardware {
class CPU;
class Bus;
}  // namespace Hardware

namespace Hardware::Instructions {

class BBR {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus, Byte mask);
};

class BBS {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus, Byte mask);
};

class RMB {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus, Byte mask);
};

class SMB {
public:
    template <bool Debug>
    static void Execute(CPU& cpu, Bus& bus, Byte mask);
};

class TRB {
public:
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
};

class TSB {
public:
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
};

}  // namespace Hardware::Instructions

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"

namespace Hardware::Instructions {

template <bool Debug>
inline void BBR::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte zpAddr = cpu.FetchByte<Debug>(bus);
    const auto offset = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    const Byte val = cpu.ReadByte<Debug>(zpAddr, bus);

    if ((val & mask) == 0) {
        const Word oldPC = cpu.PC;
        const Word target = static_cast<Word>(oldPC + offset);
        cpu.remainingCycles++;
        cpu.AddPageCrossPenalty<Debug>(oldPC, target);
        cpu.PC = target;
        if (((oldPC ^ target) & 0xFF00U) != 0U) [[unlikely]] {
            cpu.UpdatePagePtr(bus);
        }
    }
}

template <bool Debug>
inline void BBS::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte zpAddr = cpu.FetchByte<Debug>(bus);
    const auto offset = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    const Byte val = cpu.ReadByte<Debug>(zpAddr, bus);

    if ((val & mask) != 0) {
        const Word oldPC = cpu.PC;
        const Word target = static_cast<Word>(oldPC + offset);
        cpu.remainingCycles++;
        cpu.AddPageCrossPenalty<Debug>(oldPC, target);
        cpu.PC = target;
        if (((oldPC ^ target) & 0xFF00U) != 0U) [[unlikely]] {
            cpu.UpdatePagePtr(bus);
        }
    }
}

template <bool Debug>
inline void RMB::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte data = cpu.ReadByte<Debug>(ZP_Dir, bus);
    data &= static_cast<Byte>(~mask);
    bus.Write<Debug>(ZP_Dir, data);
}

template <bool Debug>
inline void SMB::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte data = cpu.ReadByte<Debug>(ZP_Dir, bus);
    data |= mask;
    bus.Write<Debug>(ZP_Dir, data);
}

template <bool Debug>
inline void TRB::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    Byte res = cpu.A & dato;

    cpu.Z = (res == 0);

    Byte res2 = (~cpu.A) & dato;
    bus.Write<Debug>(ZP_Dir, res2);
}

template <bool Debug>
inline void TRB::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    Byte res = cpu.A & dato;

    cpu.Z = (res == 0);

    Byte res2 = (~cpu.A) & dato;
    bus.Write<Debug>(Dir, res2);
}

template <bool Debug>
inline void TSB::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    Byte res = cpu.A & dato;

    cpu.Z = (res == 0);

    Byte res2 = cpu.A | dato;
    bus.Write<Debug>(ZP_Dir, res2);
}

template <bool Debug>
inline void TSB::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    Byte res = cpu.A & dato;

    cpu.Z = (res == 0);

    Byte res2 = cpu.A | dato;
    bus.Write<Debug>(Dir, res2);
}

}  // namespace Hardware::Instructions

