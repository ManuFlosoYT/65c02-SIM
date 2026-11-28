#pragma once

#include "Hardware/CPU/Instructions/InstructionSet.h"

namespace Hardware {
class CPU;
class Bus;
}  // namespace Hardware

namespace Hardware::Instructions {

class ADC {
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
    static void SetFlags(CPU& cpu, Word res, Byte dato, Byte oldA);
    static void SetFlagsBCD(CPU& cpu, Word binaryRes, Byte dato, Byte oldA);
    [[gnu::cold]] static Word ADC_Decimal(CPU& cpu, Byte dato);
    static void DoADC(CPU& cpu, Byte dato);
};

class SBC {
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
    static void SetFlags(CPU& cpu, unsigned res, Byte dato, Byte oldA);
    static void SetFlagsBCD(CPU& cpu, unsigned binaryRes, Byte dato, Byte oldA);
    [[gnu::cold]] static Word SBC_Decimal(CPU& cpu, Byte dato, unsigned binaryRes);
    static void DoSBC(CPU& cpu, Byte dato);
};

class CMP {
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
    static void SetFlags(CPU& cpu, Byte dato);
};

class CPX {
public:
    template <bool Debug>
    static void ExecuteImmediate(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu, Byte dato);
};

class CPY {
public:
    template <bool Debug>
    static void ExecuteImmediate(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu, Byte dato);
};

class INC {
public:
    template <bool Debug>
    static void ExecuteAccumulator(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSX(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu, Byte val);
};

class DEC {
public:
    template <bool Debug>
    static void ExecuteAccumulator(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZP(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteZPX(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABS(CPU& cpu, Bus& bus);
    template <bool Debug>
    static void ExecuteABSX(CPU& cpu, Bus& bus);

private:
    static void SetFlags(CPU& cpu, Byte val);
};

}  // namespace Hardware::Instructions

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"

namespace Hardware::Instructions {

inline void ADC::SetFlags(CPU& cpu, Word res, Byte dato, Byte oldA) {
    cpu.Z = (cpu.A == 0);
    cpu.N = cpu.A >> 7;
    cpu.C = static_cast<Byte>(res >> 8);
    cpu.V = static_cast<Byte>((~(oldA ^ dato) & (oldA ^ res) & 0x80U) >> 7);
}

inline void ADC::SetFlagsBCD(CPU& cpu, Word binaryRes, Byte dato, Byte oldA) {
    cpu.Z = (cpu.A == 0);
    cpu.N = cpu.A >> 7;
    cpu.V = static_cast<Byte>((~(oldA ^ dato) & (oldA ^ binaryRes) & 0x80U) >> 7);
}

[[gnu::cold]] inline Word ADC::ADC_Decimal(CPU& cpu, Byte dato) {
    Byte sumaNibbleBajo = (cpu.A & 0x0F) + (dato & 0x0F) + cpu.C;
    Byte sumaNibbleAlto = (cpu.A >> 4) + (dato >> 4);

    if (sumaNibbleBajo > 9) {
        sumaNibbleBajo += 6;
        sumaNibbleAlto++;
    }

    if (sumaNibbleAlto > 9) {
        sumaNibbleAlto += 6;
    }

    return static_cast<Word>((sumaNibbleAlto << 4) | (sumaNibbleBajo & 0x0F));
}

inline void ADC::DoADC(CPU& cpu, Byte dato) {
    const Byte oldA = cpu.A;
    if (cpu.D == 0) [[likely]] {
        const Word res = static_cast<Word>(oldA + dato + cpu.C);
        cpu.A = static_cast<Byte>(res);
        SetFlags(cpu, res, dato, oldA);
    } else {
        if (cpu.cycleAccurate) {
            cpu.remainingCycles++;
        }
        const Word binaryRes = static_cast<Word>(oldA + dato + cpu.C);
        const Word res = ADC_Decimal(cpu, dato);
        cpu.A = static_cast<Byte>(res);
        SetFlagsBCD(cpu, binaryRes, dato, oldA);
        cpu.C = (res > 0x99);
    }
}

template <bool Debug>
inline void ADC::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.X;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteABSY(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.Y;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteINDX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;
    Word Dir = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteINDY(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Word baseAddr = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Word effectiveAddr = baseAddr + cpu.Y;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    DoADC(cpu, dato);
}

template <bool Debug>
inline void ADC::ExecuteIND_ZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Word dir = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Byte dato = cpu.ReadByte<Debug>(dir, bus);
    DoADC(cpu, dato);
}

inline void SBC::SetFlags(CPU& cpu, unsigned res, Byte dato, Byte oldA) {
    cpu.Z = (cpu.A == 0);
    cpu.N = cpu.A >> 7;
    cpu.C = static_cast<Byte>(res >> 8);
    cpu.V = static_cast<Byte>(((oldA ^ res) & (oldA ^ dato) & 0x80U) >> 7);
}

inline void SBC::SetFlagsBCD(CPU& cpu, unsigned binaryRes, Byte dato, Byte oldA) {
    cpu.Z = (cpu.A == 0);
    cpu.N = cpu.A >> 7;
    cpu.V = static_cast<Byte>(((oldA ^ binaryRes) & (oldA ^ dato) & 0x80U) >> 7);
}

[[gnu::cold]] inline Word SBC::SBC_Decimal(CPU& cpu, Byte dato, unsigned binaryRes) {
    const int borrow = 1 - static_cast<int>(cpu.C);
    cpu.C = static_cast<Byte>(binaryRes >> 8);

    int diferenciaNibbleBajo = static_cast<int>(cpu.A & 0x0F) - static_cast<int>(dato & 0x0F) - borrow;
    int diferenciaNibbleAlto = static_cast<int>(cpu.A >> 4) - static_cast<int>(dato >> 4);

    if (diferenciaNibbleBajo < 0) {
        diferenciaNibbleBajo -= 6;
        diferenciaNibbleAlto--;
    }

    if (diferenciaNibbleAlto < 0) {
        diferenciaNibbleAlto -= 6;
    }

    return static_cast<Word>(((diferenciaNibbleAlto & 0x0F) << 4) | (diferenciaNibbleBajo & 0x0F));
}

inline void SBC::DoSBC(CPU& cpu, Byte dato) {
    const Byte oldA = cpu.A;
    if (cpu.D == 0) [[likely]] {
        const unsigned res = static_cast<unsigned>(oldA) + static_cast<Byte>(~dato) + cpu.C;
        cpu.A = static_cast<Byte>(res);
        SetFlags(cpu, res, dato, oldA);
    } else {
        if (cpu.cycleAccurate) {
            cpu.remainingCycles++;
        }
        const unsigned binaryRes = static_cast<unsigned>(oldA) + static_cast<Byte>(~dato) + cpu.C;
        const Word res = SBC_Decimal(cpu, dato, binaryRes);
        cpu.A = static_cast<Byte>(res);
        SetFlagsBCD(cpu, binaryRes, dato, oldA);
    }
}

template <bool Debug>
inline void SBC::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.X;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteABSY(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.Y;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteINDX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;
    Word Dir = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteINDY(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Word baseAddr = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Word effectiveAddr = baseAddr + cpu.Y;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    DoSBC(cpu, dato);
}

template <bool Debug>
inline void SBC::ExecuteIND_ZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Word dir = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Byte dato = cpu.ReadByte<Debug>(dir, bus);
    DoSBC(cpu, dato);
}

inline void CMP::SetFlags(CPU& cpu, Byte dato) {
    const unsigned diff = static_cast<unsigned>(cpu.A) - dato;
    cpu.C = (diff < 0x100U);
    cpu.Z = (diff == 0);
    cpu.N = static_cast<Byte>((diff >> 7) & 1U);
}

template <bool Debug>
inline void CMP::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);

    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);

    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;

    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);

    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.X;

    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);

    Word Dir = effectiveAddr;

    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteABSY(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.Y;

    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);

    Word Dir = effectiveAddr;

    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteINDX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;

    Word Dir = cpu.ReadWordZP<Debug>(ZP_Dir, bus);

    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteINDY(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);

    Word baseAddr = cpu.ReadWordZP<Debug>(ZP_Dir, bus);
    Word effectiveAddr = baseAddr + cpu.Y;

    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);

    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CMP::ExecuteIND_ZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);

    Word dir = cpu.ReadWordZP<Debug>(ZP_Dir, bus);

    Byte dato = cpu.ReadByte<Debug>(dir, bus);
    SetFlags(cpu, dato);
}

inline void CPX::SetFlags(CPU& cpu, Byte dato) {
    const unsigned diff = static_cast<unsigned>(cpu.X) - dato;
    cpu.C = (diff < 0x100U);
    cpu.Z = (diff == 0);
    cpu.N = static_cast<Byte>((diff >> 7) & 1U);
}

template <bool Debug>
inline void CPX::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);

    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CPX::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);

    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CPX::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);

    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu, dato);
}

inline void CPY::SetFlags(CPU& cpu, Byte dato) {
    const unsigned diff = static_cast<unsigned>(cpu.Y) - dato;
    cpu.C = (diff < 0x100U);
    cpu.Z = (diff == 0);
    cpu.N = static_cast<Byte>((diff >> 7) & 1U);
}

template <bool Debug>
inline void CPY::ExecuteImmediate(CPU& cpu, Bus& bus) {
    Byte dato = cpu.FetchByte<Debug>(bus);

    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CPY::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);

    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    SetFlags(cpu, dato);
}

template <bool Debug>
inline void CPY::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);

    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    SetFlags(cpu, dato);
}

inline void INC::SetFlags(CPU& cpu, Byte val) {
    cpu.Z = (val == 0);
    cpu.N = val >> 7;
}

template <bool Debug>
inline void INC::ExecuteAccumulator(CPU& cpu, Bus& bus) {
    const Byte res = static_cast<Byte>(cpu.A + 1);
    cpu.A = res;
    SetFlags(cpu, res);
}

template <bool Debug>
inline void INC::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    dato++;
    SetFlags(cpu, dato);
    bus.Write<Debug>(ZP_Dir, dato);
}

template <bool Debug>
inline void INC::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    dato++;
    SetFlags(cpu, dato);
    bus.Write<Debug>(ZP_Dir, dato);
}

template <bool Debug>
inline void INC::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    dato++;
    SetFlags(cpu, dato);
    bus.Write<Debug>(Dir, dato);
}

template <bool Debug>
inline void INC::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.X;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    dato++;
    SetFlags(cpu, dato);
    bus.Write<Debug>(effectiveAddr, dato);
}

inline void DEC::SetFlags(CPU& cpu, Byte val) {
    cpu.Z = (val == 0);
    cpu.N = val >> 7;
}

template <bool Debug>
inline void DEC::ExecuteAccumulator(CPU& cpu, Bus& bus) {
    const Byte res = static_cast<Byte>(cpu.A - 1);
    cpu.A = res;
    SetFlags(cpu, res);
}

template <bool Debug>
inline void DEC::ExecuteZP(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    dato--;
    SetFlags(cpu, dato);
    bus.Write<Debug>(ZP_Dir, dato);
}

template <bool Debug>
inline void DEC::ExecuteZPX(CPU& cpu, Bus& bus) {
    Byte ZP_Dir = cpu.FetchByte<Debug>(bus);
    ZP_Dir += cpu.X;
    Byte dato = cpu.ReadByte<Debug>(ZP_Dir, bus);
    dato--;
    SetFlags(cpu, dato);
    bus.Write<Debug>(ZP_Dir, dato);
}

template <bool Debug>
inline void DEC::ExecuteABS(CPU& cpu, Bus& bus) {
    Word Dir = cpu.FetchWord<Debug>(bus);
    Byte dato = cpu.ReadByte<Debug>(Dir, bus);
    dato--;
    SetFlags(cpu, dato);
    bus.Write<Debug>(Dir, dato);
}

template <bool Debug>
inline void DEC::ExecuteABSX(CPU& cpu, Bus& bus) {
    Word baseAddr = cpu.FetchWord<Debug>(bus);
    Word effectiveAddr = baseAddr + cpu.X;
    cpu.AddPageCrossPenalty<Debug>(baseAddr, effectiveAddr);
    Byte dato = cpu.ReadByte<Debug>(effectiveAddr, bus);
    dato--;
    SetFlags(cpu, dato);
    bus.Write<Debug>(effectiveAddr, dato);
}

}  // namespace Hardware::Instructions

