#pragma once

namespace Hardware {
class CPU;
class Bus;
}  // namespace Hardware

namespace Hardware::Instructions {

class LDA {
public:
    template <bool Debug>
    static void ExecuteImmediate(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSY(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteINDX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteINDY(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteIND_ZP(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu);
};

class LDX {
public:
    template <bool Debug>
    static void ExecuteImmediate(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPY(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSY(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu);
};

class LDY {
public:
    template <bool Debug>
    static void ExecuteImmediate(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSX(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu);
};

class STA {
public:
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSY(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteINDX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteINDY(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteIND_ZP(CPU& cpu, Bus& bus);
};

class STX {
public:
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPY(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
};

class STY {
public:
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
};

class STZ {
public:
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSX(CPU& cpu, Bus& bus);
};

}  // namespace Hardware::Instructions

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/AddressingModes.h"
#include "Hardware/Core/Bus.h"

namespace Hardware::Instructions {

inline void LDA::SetFlags(CPU& cpu) {
    cpu.UpdateZN(cpu.A);
}

template <bool Debug>
inline void LDA::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);
    cpu.A = dato;

    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);

    cpu.A = cpu.ReadByteZP<Debug>(ZP_Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPX<Debug>(cpu, bus);

    cpu.A = cpu.ReadByteZP<Debug>(ZP_Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);

    cpu.A = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word effectiveAddr = Addressing::ABSX<Debug, true>(cpu, bus);

    cpu.A = cpu.ReadByte<Debug>(effectiveAddr, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteABSY(CPU& cpu, Bus& bus) {
    Word effectiveAddr = Addressing::ABSY<Debug, true>(cpu, bus);

    cpu.A = cpu.ReadByte<Debug>(effectiveAddr, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteINDX(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::INDX<Debug>(cpu, bus);

    cpu.A = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteINDY(CPU& cpu, Bus& bus) {
    Word effectiveAddr = Addressing::INDY<Debug, true>(cpu, bus);

    cpu.A = cpu.ReadByte<Debug>(effectiveAddr, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDA::ExecuteIND_ZP(CPU& cpu, Bus& bus) {
    Word dir = Addressing::IND_ZP<Debug>(cpu, bus);

    cpu.A = cpu.ReadByte<Debug>(dir, bus);
    SetFlags(cpu);
}

inline void LDX::SetFlags(CPU& cpu) {
    cpu.UpdateZN(cpu.X);
}

template <bool Debug>
inline void LDX::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);
    cpu.X = dato;

    SetFlags(cpu);
}

template <bool Debug>
inline void LDX::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);

    cpu.X = cpu.ReadByteZP<Debug>(ZP_Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDX::ExecuteZPY(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPY<Debug>(cpu, bus);

    cpu.X = cpu.ReadByteZP<Debug>(ZP_Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDX::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);

    cpu.X = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDX::ExecuteABSY(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABSY<Debug, true>(cpu, bus);

    cpu.X = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu);
}

inline void LDY::SetFlags(CPU& cpu) {
    cpu.UpdateZN(cpu.Y);
}

template <bool Debug>
inline void LDY::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);
    cpu.Y = dato;

    SetFlags(cpu);
}

template <bool Debug>
inline void LDY::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);

    cpu.Y = cpu.ReadByteZP<Debug>(ZP_Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDY::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPX<Debug>(cpu, bus);

    cpu.Y = cpu.ReadByteZP<Debug>(ZP_Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDY::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);

    cpu.Y = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void LDY::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABSX<Debug, true>(cpu, bus);

    cpu.Y = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu);
}

template <bool Debug>
inline void STA::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, cpu.A, bus);
}

template <bool Debug>
inline void STA::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPX<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, cpu.A, bus);
}

template <bool Debug>
inline void STA::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);
    bus.Write<Debug>(Dir, cpu.A);
}

template <bool Debug>
inline void STA::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABSX<Debug, false>(cpu, bus);
    bus.Write<Debug>(Dir, cpu.A);
}

template <bool Debug>
inline void STA::ExecuteABSY(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABSY<Debug, false>(cpu, bus);
    bus.Write<Debug>(Dir, cpu.A);
}

template <bool Debug>
inline void STA::ExecuteINDX(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::INDX<Debug>(cpu, bus);
    bus.Write<Debug>(Dir, cpu.A);
}

template <bool Debug>
inline void STA::ExecuteINDY(CPU& cpu, Bus& bus) {
    Word dir = Addressing::INDY<Debug, false>(cpu, bus);

    bus.Write<Debug>(dir, cpu.A);
}

template <bool Debug>
inline void STA::ExecuteIND_ZP(CPU& cpu, Bus& bus) {
    Word dir = Addressing::IND_ZP<Debug>(cpu, bus);

    bus.Write<Debug>(dir, cpu.A);
}

template <bool Debug>
inline void STX::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, cpu.X, bus);
}

template <bool Debug>
inline void STX::ExecuteZPY(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPY<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, cpu.X, bus);
}

template <bool Debug>
inline void STX::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);
    bus.Write<Debug>(Dir, cpu.X);
}

template <bool Debug>
inline void STY::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, cpu.Y, bus);
}

template <bool Debug>
inline void STY::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPX<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, cpu.Y, bus);
}

template <bool Debug>
inline void STY::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);
    bus.Write<Debug>(Dir, cpu.Y);
}

template <bool Debug>
inline void STZ::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZP<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, 0, bus);
}

template <bool Debug>
inline void STZ::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = Addressing::ZPX<Debug>(cpu, bus);
    cpu.WriteByteZP<Debug>(ZP_Dir, 0, bus);
}

template <bool Debug>
inline void STZ::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABS<Debug>(cpu, bus);
    bus.Write<Debug>(Dir, 0);
}

template <bool Debug>
inline void STZ::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word Dir = Addressing::ABSX<Debug, false>(cpu, bus);
    bus.Write<Debug>(Dir, 0);
}

}  // namespace Hardware::Instructions

