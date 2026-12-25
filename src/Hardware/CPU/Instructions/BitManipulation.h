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
#include "Hardware/CPU/Instructions/AddressingModes.h"
#include "Hardware/Core/Bus.h"

namespace Hardware::Instructions {

template <bool Debug>
inline void BBR::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte zpAddr = Addressing::ZP<Debug>(cpu, bus);
    const auto offset = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    const Byte val = cpu.ReadByteZP<Debug>(zpAddr, bus);

    if ((val & mask) == 0) {
        Addressing::BranchRelative<Debug>(cpu, bus, offset);
    }
}

template <bool Debug>
inline void BBS::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte zpAddr = Addressing::ZP<Debug>(cpu, bus);
    const auto offset = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    const Byte val = cpu.ReadByteZP<Debug>(zpAddr, bus);

    if ((val & mask) != 0) {
        Addressing::BranchRelative<Debug>(cpu, bus, offset);
    }
}

template <bool Debug>
inline void RMB::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(ZP_Dir, bus, [mask](Byte data) {
        return static_cast<Byte>(data & static_cast<Byte>(~mask));
    });
}

template <bool Debug>
inline void SMB::Execute(CPU& cpu, Bus& bus, Byte mask) {
    const Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(ZP_Dir, bus, [mask](Byte data) {
        return static_cast<Byte>(data | mask);
    });
}

template <bool Debug>
inline void TRB::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(ZP_Dir, bus, [&cpu](Byte dato) {
        cpu.Z = static_cast<Byte>((cpu.A & dato) == 0);
        return static_cast<Byte>((~cpu.A) & dato);
    });
}

template <bool Debug>
inline void TRB::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(Dir, bus, [&cpu](Byte dato) {
        cpu.Z = static_cast<Byte>((cpu.A & dato) == 0);
        return static_cast<Byte>((~cpu.A) & dato);
    });
}

template <bool Debug>
inline void TSB::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(ZP_Dir, bus, [&cpu](Byte dato) {
        cpu.Z = static_cast<Byte>((cpu.A & dato) == 0);
        return static_cast<Byte>(cpu.A | dato);
    });
}

template <bool Debug>
inline void TSB::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(Dir, bus, [&cpu](Byte dato) {
        cpu.Z = static_cast<Byte>((cpu.A & dato) == 0);
        return static_cast<Byte>(cpu.A | dato);
    });
}

}  // namespace Hardware::Instructions

