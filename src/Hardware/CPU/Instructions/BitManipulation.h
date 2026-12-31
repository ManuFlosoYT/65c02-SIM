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

template <bool Debug, bool BranchIfSet>
[[gnu::always_inline]] inline void ExecuteBitBranch(CPU& cpu, Bus& bus, Byte mask) {
    const Byte zpAddr = Addressing::ZP<Debug>(cpu, bus);
    const auto offset = static_cast<int8_t>(cpu.FetchByte<Debug>(bus));
    const Byte val = cpu.ReadByteZP<Debug>(zpAddr, bus);
    if constexpr (BranchIfSet) {
        if ((val & mask) != 0) {
            Addressing::BranchRelative<Debug>(cpu, bus, offset);
        }
    } else {
        if ((val & mask) == 0) {
            Addressing::BranchRelative<Debug>(cpu, bus, offset);
        }
    }
}

template <bool Debug, bool SetBit>
[[gnu::always_inline]] inline void ExecuteBitModify(CPU& cpu, Bus& bus, Byte mask) {
    const Byte zpDir = Addressing::ZP<Debug>(cpu, bus);
    cpu.ModifyByte<Debug>(zpDir, bus, [mask](Byte data) {
        if constexpr (SetBit) {
            return static_cast<Byte>(data | mask);
        }
        return static_cast<Byte>(data & static_cast<Byte>(~mask));
    });
}

template <bool Debug, bool SetBits>
[[gnu::always_inline]] inline void ExecuteTestAndModify(CPU& cpu, Bus& bus, Word addr) {
    cpu.ModifyByte<Debug>(addr, bus, [&cpu](Byte dato) {
        cpu.Z = static_cast<Byte>((cpu.A & dato) == 0);
        if constexpr (SetBits) {
            return static_cast<Byte>(cpu.A | dato);
        }
        return static_cast<Byte>((~cpu.A) & dato);
    });
}

template <bool Debug>
inline void BBR::Execute(CPU& cpu, Bus& bus, Byte mask) {
    ExecuteBitBranch<Debug, false>(cpu, bus, mask);
}

template <bool Debug>
inline void BBS::Execute(CPU& cpu, Bus& bus, Byte mask) {
    ExecuteBitBranch<Debug, true>(cpu, bus, mask);
}

template <bool Debug>
inline void RMB::Execute(CPU& cpu, Bus& bus, Byte mask) {
    ExecuteBitModify<Debug, false>(cpu, bus, mask);
}

template <bool Debug>
inline void SMB::Execute(CPU& cpu, Bus& bus, Byte mask) {
    ExecuteBitModify<Debug, true>(cpu, bus, mask);
}

template <bool Debug>
inline void TRB::ExecuteZP(CPU& cpu, Bus& bus) {
    ExecuteTestAndModify<Debug, false>(cpu, bus, Addressing::ZP<Debug>(cpu, bus));
}

template <bool Debug>
inline void TRB::ExecuteABS(CPU& cpu, Bus& bus) {
    ExecuteTestAndModify<Debug, false>(cpu, bus, Addressing::ABS<Debug>(cpu, bus));
}

template <bool Debug>
inline void TSB::ExecuteZP(CPU& cpu, Bus& bus) {
    ExecuteTestAndModify<Debug, true>(cpu, bus, Addressing::ZP<Debug>(cpu, bus));
}

template <bool Debug>
inline void TSB::ExecuteABS(CPU& cpu, Bus& bus) {
    ExecuteTestAndModify<Debug, true>(cpu, bus, Addressing::ABS<Debug>(cpu, bus));
}

}  // namespace Hardware::Instructions

