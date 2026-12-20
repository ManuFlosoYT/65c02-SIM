#pragma once
#include <atomic>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <type_traits>

#include "Hardware/Core/Bus.h"
#include "Hardware/Core/SubroutineProfiler.h"
#include "Hardware/CPU/CPURegisters.h"

using Byte = uint8_t;
using Word = uint16_t;

namespace Hardware {

class CPU;
class SubroutineProfiler;
namespace CPUDispatch {
template <bool Debug>
[[gnu::noinline]] int Dispatch(CPU& cpu, Bus& bus);
}

class CPU : public CPURegisters {
   public:
    bool waiting = false;
    bool cycleAccurate = true;
    const Byte* current_page_base = nullptr;
    int remainingCycles = 0;

    Word instructionPC = 0;
    bool isInit = false;
    bool pagePtrValid = false;
    std::atomic<bool> pendingNMI{false};
    uint64_t cycleCount = 0;
    SubroutineProfiler* profiler = nullptr;

    bool SaveState(std::ostream& out) const;
    bool LoadState(std::istream& inputStream);

    void Reset();

    int Execute(Bus& bus);

    template <bool Debug>
    int Step(Bus& bus);
    template <bool Debug>
    int StepCycleAccurate(Bus& bus);
    template <bool Debug>
    int StepFast(Bus& bus);

    template <bool Debug = false>
    void EnsureInit(Bus& bus) {
        if (!isInit) {
            PC = ReadWord<Debug>(0xFFFC, bus);
            UpdatePagePtr(bus);
            isInit = true;
        } else if (!pagePtrValid) {
            UpdatePagePtr(bus);
        }
    }

    template <bool Debug>
    void IRQ(Bus& bus);
    void IRQ(Bus& bus);

    template <bool Debug>
    void NMI(Bus& bus);

    template <bool Debug>
    int Dispatch(Bus& bus);

    [[nodiscard]] bool IsCycleAccurate() const;
    void SetCycleAccurate(bool enabled);
    [[nodiscard]] int GetRemainingCycles() const;

    void SetProfiler(SubroutineProfiler* prof) { profiler = prof; }
    [[nodiscard]] SubroutineProfiler* GetProfiler() const { return profiler; }
    [[nodiscard]] uint64_t GetCycleCount() const { return cycleCount; }

    template <bool Debug>
    inline void TraceJSR(Word target, Word returnAddr) {
        if constexpr (Debug) {
            if (profiler != nullptr && profiler->IsEnabled()) {
                profiler->OnJSR(target, returnAddr, cycleCount);
            }
        }
    }
    template <bool Debug>
    inline void TraceRTS() {
        if constexpr (Debug) {
            if (profiler != nullptr && profiler->IsEnabled()) {
                profiler->OnRTS(cycleCount);
            }
        }
    }
    template <bool Debug>
    inline void TraceBRK(Word target, Word returnAddr) {
        if constexpr (Debug) {
            if (profiler != nullptr && profiler->IsEnabled()) {
                profiler->OnBRK(target, returnAddr, cycleCount);
            }
        }
    }
    template <bool Debug>
    inline void TraceRTI() {
        if constexpr (Debug) {
            if (profiler != nullptr && profiler->IsEnabled()) {
                profiler->OnRTI(cycleCount);
            }
        }
    }

    [[nodiscard]] bool HasPendingNMI() const { return pendingNMI.load(std::memory_order_relaxed); }
    void TriggerNMI() { pendingNMI.store(true, std::memory_order_relaxed); }
    void ClearPendingNMI() { pendingNMI.store(false, std::memory_order_relaxed); }

    template <bool Debug>
    void AddPageCrossPenalty(Word baseAddr, Word effectiveAddr);

    [[gnu::cold]] inline void UpdatePagePtr(Bus& bus);

    template <bool Debug>
    Byte FetchOpcode(Bus& bus);
    template <bool Debug>
    Byte FetchByte(Bus& bus);
    template <bool Debug>
    Word FetchWord(Bus& bus);
    template <bool Debug>
    Byte ReadByte(Word addr, Bus& bus);
    template <bool Debug>
    Word ReadWord(Word addr, Bus& bus);
    template <bool Debug>
    Word ReadWordZP(Byte zpAddr, Bus& bus);

    template <bool Debug>
    void PushByte(Byte val, Bus& bus);
    template <bool Debug>
    Byte PopByte(Bus& bus);
    template <bool Debug>
    void PushWord(Word val, Bus& bus);
    template <bool Debug>
    Word PopWord(Bus& bus);

   private:
    template <bool Debug, uint8_t CdlFlag>
    [[gnu::always_inline]] inline Byte FetchPCByte(Bus& bus);

    template <bool Debug, Word VectorAddr>
    inline void EnterInterrupt(Bus& bus, std::string_view traceName);
};

static_assert(!std::is_polymorphic_v<CPU>);

}  // namespace Hardware

#include "Hardware/CPU/Dispatch.h"

inline void Hardware::CPU::Reset() {
    CPURegisters::Reset();
    waiting = false;
    current_page_base = nullptr;
    remainingCycles = 0;
    instructionPC = 0;
    isInit = false;
    pagePtrValid = false;
    pendingNMI.store(false, std::memory_order_relaxed);
    cycleCount = 0;
    if (profiler != nullptr) {
        profiler->Reset();
    }
}

inline int Hardware::CPU::Execute(Bus& bus) {
    if (bus.HasActiveHooks()) {
        while (true) {
            int res = Step<true>(bus);
            if (res != 0) {
                return res;
            }
        }
    } else {
        while (true) {
            int res = Step<false>(bus);
            if (res != 0) {
                return res;
            }
        }
    }
    return 0;
}

template <bool Debug>
inline int Hardware::CPU::Step(Bus& bus) {
    if (cycleAccurate) {
        return StepCycleAccurate<Debug>(bus);
    }
    int res = StepFast<Debug>(bus);
    remainingCycles = 0;
    return res;
}

template <bool Debug>
inline int Hardware::CPU::StepCycleAccurate(Bus& bus) {
    if constexpr (Debug) {
        cycleCount++;
    }
    if (remainingCycles > 0) [[likely]] {
        remainingCycles--;
        return 0;
    }

    EnsureInit<Debug>(bus);

    if (waiting) [[unlikely]] {
        return 0;
    }

    return Dispatch<Debug>(bus);
}

template <bool Debug>
inline int Hardware::CPU::StepFast(Bus& bus) {
    EnsureInit<Debug>(bus);

    if (waiting) [[unlikely]] {
        return 0;
    }

    if constexpr (Debug) {
        const int prevRemaining = remainingCycles;
        const int exitCode = Dispatch<Debug>(bus);
        cycleCount += static_cast<uint64_t>(1 + remainingCycles - prevRemaining);
        return exitCode;
    }
    return Dispatch<Debug>(bus);
}

template <bool Debug, Hardware::Word VectorAddr>
inline void Hardware::CPU::EnterInterrupt(Bus& bus, std::string_view traceName) {
    if (cycleAccurate) {
        remainingCycles += 7;
    }
    if constexpr (Debug) {
        if (profiler != nullptr) {
            profiler->OnInterrupt(VectorAddr, cycleCount, traceName);
        }
    }
    if constexpr (VectorAddr == 0xFFFA) {
        waiting = false;
        pendingNMI.store(false, std::memory_order_relaxed);
    }
    PushWord<Debug>(PC, bus);
    B = 0;
    PushByte<Debug>(GetStatus(), bus);
    I = 1;
    D = 0;
    PC = ReadWord<Debug>(VectorAddr, bus);
    UpdatePagePtr(bus);
}

template <bool Debug>
inline void Hardware::CPU::IRQ(Bus& bus) {
    waiting = false;
    if (!I) {
        EnterInterrupt<Debug, 0xFFFE>(bus, "IRQ");
    }
}

template <bool Debug>
inline void Hardware::CPU::NMI(Bus& bus) {
    EnterInterrupt<Debug, 0xFFFA>(bus, "NMI");
}

template <bool Debug>
inline int Hardware::CPU::Dispatch(Bus& bus) {
    return CPUDispatch::Dispatch<Debug>(*this, bus);
}

inline bool Hardware::CPU::IsCycleAccurate() const { return cycleAccurate; }
inline void Hardware::CPU::SetCycleAccurate(bool enabled) { cycleAccurate = enabled; }
inline int Hardware::CPU::GetRemainingCycles() const { return remainingCycles; }

template <bool Debug>
inline void Hardware::CPU::AddPageCrossPenalty(Word baseAddr, Word effectiveAddr) {
    if constexpr (!Debug) {
        remainingCycles += static_cast<int>(cycleAccurate) & static_cast<int>((baseAddr ^ effectiveAddr) > 0xFFU);
    } else {
        if (cycleAccurate && ((baseAddr ^ effectiveAddr) > 0xFFU)) [[unlikely]] {
            remainingCycles++;
            if (profiler != nullptr && profiler->IsEnabled()) [[unlikely]] {
                profiler->OnPageCross(instructionPC, baseAddr, effectiveAddr);
            }
        }
    }
}

[[gnu::cold]] inline void Hardware::CPU::UpdatePagePtr(Bus& bus) {
    current_page_base = bus.GetPageReadPtr(PC >> 8);
    pagePtrValid = true;
}

template <bool Debug, uint8_t CdlFlag>
[[gnu::always_inline]] inline Hardware::Byte Hardware::CPU::FetchPCByte(Bus& bus) {
    if constexpr (Debug) {
        if constexpr (CdlFlag == CDL_OPCODE) {
            instructionPC = PC;
        }
        bus.LogCDL(PC, CdlFlag);
    }
    Byte dato = 0;
    if (current_page_base != nullptr) [[likely]] {
        dato = current_page_base[static_cast<Byte>(PC)];
    } else {
        dato = bus.Read<Debug>(PC);
    }
    PC++;
    if ((PC & 0xFF) == 0) [[unlikely]] {
        UpdatePagePtr(bus);
    }
    return dato;
}

template <bool Debug>
inline Hardware::Byte Hardware::CPU::FetchOpcode(Bus& bus) {
    return FetchPCByte<Debug, CDL_OPCODE>(bus);
}

template <bool Debug>
inline Hardware::Byte Hardware::CPU::FetchByte(Bus& bus) {
    return FetchPCByte<Debug, CDL_OPERAND>(bus);
}

template <bool Debug>
inline Hardware::Word Hardware::CPU::FetchWord(Bus& bus) {
    const Byte lo = static_cast<Byte>(PC);
    if (current_page_base != nullptr && lo < 0xFE) [[likely]] {
        if constexpr (Debug) {
            bus.LogCDL(PC, CDL_OPERAND);
            bus.LogCDL(static_cast<Word>(PC + 1), CDL_OPERAND);
        }
        const Word dato = static_cast<Word>(current_page_base[lo]) |
                          (static_cast<Word>(current_page_base[lo + 1]) << 8);
        PC += 2;
        return dato;
    }
    Word dato = FetchByte<Debug>(bus);
    dato |= (FetchByte<Debug>(bus) << 8);
    return dato;
}

template <bool Debug>
inline Hardware::Byte Hardware::CPU::ReadByte(Word addr, Bus& bus) {
    if constexpr (Debug) {
        bus.LogCDL(addr, CDL_DATA);
    }
    return bus.Read<Debug>(addr);
}

template <bool Debug>
inline Hardware::Word Hardware::CPU::ReadWord(Word addr, Bus& bus) {
    if constexpr (Debug) {
        bus.LogCDL(addr, CDL_DATA);
        bus.LogCDL(static_cast<Word>(addr + 1), CDL_DATA);
    }
    if constexpr (!Debug) {
        if ((addr & 0xFF) != 0xFF) [[likely]] {
            if (const Byte* page = bus.GetPageReadPtr(addr >> 8)) [[likely]] {
                const Word offset = addr & 0xFF;
                return static_cast<Word>(page[offset]) | (static_cast<Word>(page[offset + 1]) << 8);
            }
        }
    }
    Word dato = bus.Read<Debug>(addr);
    dato |= (bus.Read<Debug>(addr + 1) << 8);
    return dato;
}

template <bool Debug>
inline Hardware::Word Hardware::CPU::ReadWordZP(Byte zpAddr, Bus& bus) {
    if constexpr (Debug) {
        bus.LogCDL(zpAddr, CDL_ZP_POINTER);
        bus.LogCDL(static_cast<Byte>(zpAddr + 1), CDL_ZP_POINTER);
    }
    if constexpr (!Debug) {
        if (zpAddr != 0xFF) [[likely]] {
            if (const Byte* page0 = bus.GetPageReadPtr(0)) [[likely]] {
                return static_cast<Word>(page0[zpAddr]) | (static_cast<Word>(page0[zpAddr + 1]) << 8);
            }
        }
    }
    Word low = bus.Read<Debug>(zpAddr);
    Word high = bus.Read<Debug>(static_cast<Byte>(zpAddr + 1));
    return low | (high << 8);
}

template <bool Debug>
inline void Hardware::CPU::PushByte(Byte val, Bus& bus) {
    const Byte sp = static_cast<Byte>(SP);
    if constexpr (!Debug) {
        if (Byte* stackPage = bus.GetPageWritePtr(1)) [[likely]] {
            stackPage[sp] = val;
            SP = static_cast<Word>(0x0100U | static_cast<Byte>(sp - 1));
            return;
        }
    }
    bus.Write<Debug>(static_cast<Word>(0x0100U | sp), val);
    SP = static_cast<Word>(0x0100U | static_cast<Byte>(sp - 1));
}

template <bool Debug>
inline Hardware::Byte Hardware::CPU::PopByte(Bus& bus) {
    const Byte sp = static_cast<Byte>(static_cast<Byte>(SP) + 1);
    SP = static_cast<Word>(0x0100U | sp);
    if constexpr (!Debug) {
        if (const Byte* stackPage = bus.GetPageReadPtr(1)) [[likely]] {
            return stackPage[sp];
        }
    }
    return bus.Read<Debug>(static_cast<Word>(0x0100U | sp));
}

template <bool Debug>
inline void Hardware::CPU::PushWord(Word val, Bus& bus) {
    Byte sp = static_cast<Byte>(SP);
    if constexpr (!Debug) {
        if (Byte* stackPage = bus.GetPageWritePtr(1)) [[likely]] {
            stackPage[sp] = static_cast<Byte>((val >> 8) & 0xFFU);
            sp = static_cast<Byte>(sp - 1);
            stackPage[sp] = static_cast<Byte>(val & 0xFFU);
            SP = static_cast<Word>(0x0100U | static_cast<Byte>(sp - 1));
            return;
        }
    }
    bus.Write<Debug>(static_cast<Word>(0x0100U | sp), static_cast<Byte>((val >> 8) & 0xFFU));
    sp = static_cast<Byte>(sp - 1);
    bus.Write<Debug>(static_cast<Word>(0x0100U | sp), static_cast<Byte>(val & 0xFFU));
    SP = static_cast<Word>(0x0100U | static_cast<Byte>(sp - 1));
}

template <bool Debug>
inline Hardware::Word Hardware::CPU::PopWord(Bus& bus) {
    Byte sp = static_cast<Byte>(SP);
    if constexpr (!Debug) {
        if (const Byte* stackPage = bus.GetPageReadPtr(1)) [[likely]] {
            sp = static_cast<Byte>(sp + 1);
            const Word low = stackPage[sp];
            sp = static_cast<Byte>(sp + 1);
            const Word high = stackPage[sp];
            SP = static_cast<Word>(0x0100U | sp);
            return static_cast<Word>(low | (high << 8));
        }
    }
    sp = static_cast<Byte>(sp + 1);
    const Word low = bus.Read<Debug>(static_cast<Word>(0x0100U | sp));
    sp = static_cast<Byte>(sp + 1);
    const Word high = bus.Read<Debug>(static_cast<Word>(0x0100U | sp));
    SP = static_cast<Word>(0x0100U | sp);
    return static_cast<Word>(low | (high << 8));
}

inline void Hardware::CPU::IRQ(Bus& bus) {
    if (bus.HasActiveHooks()) {
        IRQ<true>(bus);
        return;
    }
    IRQ<false>(bus);
}
