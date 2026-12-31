#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Comm/VIAConstants.h"
#include "Hardware/Comm/VIAControlLines.h"
#include "Hardware/Comm/VIATimer1.h"
#include "Hardware/Comm/VIATimer2.h"
#include "Hardware/Comm/VIAShiftRegister.h"

namespace Hardware {

class VIA final : public IBusDevice {
   public:
    VIA();
    void Reset() override;

    Byte Read(Word address) override;
    Byte ReadDirect(Word address) override;
    void Write(Word address, Byte data) override;
    [[nodiscard]] inline std::string GetName() const override;

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;

    [[nodiscard]] inline Byte GetPortA() const noexcept;
    [[nodiscard]] inline Byte GetPortB() const noexcept;

    inline void SetPortBCallback(std::function<void(Byte)> callback);

    [[nodiscard]] inline Byte GetDDRB() const noexcept;
    [[nodiscard]] inline Byte GetT1L_L() const noexcept;

    [[nodiscard]] const VIAShiftRegister& GetShiftRegister() const noexcept { return shiftRegister; }
    [[nodiscard]] VIAShiftRegister& GetShiftRegister() noexcept { return shiftRegister; }

    inline void SetInputA(Byte val) noexcept;
    void SetInputB(Byte val);
    void SetCA1(bool val);
    void SetCA2(bool val);
    void SetCB1(bool val);
    void SetCB2(bool val);

    [[nodiscard]] inline bool GetCA1() const noexcept { return controlLines.GetCA1(); }
    [[nodiscard]] inline bool GetCA2() const noexcept { return controlLines.GetCA2(pcr); }
    [[nodiscard]] inline bool GetCB1() const noexcept { return controlLines.GetCB1(acr); }
    [[nodiscard]] inline bool GetCB2() const noexcept { return controlLines.GetCB2(acr, pcr, shiftRegister.sr_out_cb2); }

    inline void Clock();
    inline void Clock(uint32_t cycles);
    [[nodiscard]] uint32_t GetSafeSkipCycles() const noexcept {
        return cyclesUntilEvent == UINT32_MAX
                   ? UINT32_MAX
                   : (cyclesUntilEvent > pendingCycles + 1U ? cyclesUntilEvent - pendingCycles - 1U : 0U);
    }
    [[nodiscard]] inline bool isIRQAsserted() const noexcept;

   private:
    enum class Register : Byte {
        ORB = 0x0,
        ORA = 0x1,
        DDRB = 0x2,
        DDRA = 0x3,
        T1C_L = 0x4,
        T1C_H = 0x5,
        T1L_L = 0x6,
        T1L_H = 0x7,
        T2C_L = 0x8,
        T2C_H = 0x9,
        SR = 0xA,
        ACR = 0xB,
        PCR = 0xC,
        IFR = 0xD,
        IER = 0xE,
        ORA_NH = 0xF
    };

    static constexpr uint8_t SLOW_CA2_PULSE = 0x01;
    static constexpr uint8_t SLOW_CB1_PULSE = 0x02;
    static constexpr uint8_t SLOW_CB2_PULSE = 0x04;
    static constexpr uint8_t SLOW_SR_ACTIVE = 0x08;
    static constexpr uint8_t SLOW_PULSE_MASK = SLOW_CA2_PULSE | SLOW_CB1_PULSE | SLOW_CB2_PULSE;

    // Hot timers and scalar registers packed into Cache Line 0 before port_b_callback
    VIATimer1 timer1;
    VIATimer2 timer2;
    VIAShiftRegister shiftRegister;

    uint32_t pendingCycles = 0;
    uint32_t cyclesUntilEvent = UINT32_MAX;
    bool anyActive = false;
    uint8_t slowFlags = 0;
    Byte t2Step = 1;
    Byte acr = 0;
    Byte ifr = 0;
    Byte ier = 0;
    Byte orb = 0;
    Byte ora = 0;
    Byte ddrb = 0;
    Byte ddra = 0;
    Byte pcr = 0;
    Byte ira = 0x00;
    Byte irb = 0x00;
    Byte ira_latched = 0;
    Byte irb_latched = 0;
    bool ira_latch_full = false;
    bool irb_latch_full = false;
    VIAControlLines controlLines;

    std::function<void(Byte)> port_b_callback;

    void RecalculateNextEvent() noexcept {
        if (slowFlags != 0) {
            cyclesUntilEvent = 1U;
            return;
        }
        if (!anyActive) {
            cyclesUntilEvent = UINT32_MAX;
            return;
        }
        const Byte sr_mode = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
        const bool t2_sr_reload = ((VIAConstants::kSrT2ReloadMask >> sr_mode) & 1U) != 0U;
        const bool t1NeedsWake = timer1.t1Active || ((acr & VIAConstants::kAcrT1ControlMask) != 0U);
        const bool t2NeedsWake = (t2Step != 0) && (timer2.t2_interrupt_armed || t2_sr_reload);
        const uint32_t t1Next = t1NeedsWake ? (static_cast<uint32_t>(timer1.t1c) + 1U) : UINT32_MAX;
        const uint32_t t2Next = t2NeedsWake ? (static_cast<uint32_t>(timer2.t2c) + 1U) : UINT32_MAX;
        cyclesUntilEvent = std::min(t1Next, t2Next);
    }

    inline void FlushPendingCycles() noexcept {
        if (pendingCycles != 0U) {
            timer1.t1c = static_cast<Word>(timer1.t1c - pendingCycles);
            timer2.t2c = static_cast<Word>(timer2.t2c - (pendingCycles * static_cast<uint32_t>(t2Step)));
            pendingCycles = 0U;
            RecalculateNextEvent();
        }
    }

    void UpdateAnyActive() noexcept {
        const Byte sr_mode = static_cast<Byte>((acr >> VIAConstants::kAcrSrModeShift) & VIAConstants::kAcrSrModeMask);
        const bool t2_sr_reload = ((VIAConstants::kSrT2ReloadMask >> sr_mode) & 1U) != 0U;
        if (shiftRegister.sr_active && (sr_mode == 2 || sr_mode == 6)) {
            slowFlags |= SLOW_SR_ACTIVE;
        } else {
            slowFlags &= static_cast<uint8_t>(~SLOW_SR_ACTIVE);
        }
        anyActive = timer1.t1Active || ((acr & VIAConstants::kAcrT1ControlMask) != 0U) || timer2.t2_interrupt_armed ||
                    t2_sr_reload || slowFlags != 0;
        RecalculateNextEvent();
    }

    void SyncAndClockSlow();
    void ClockMultiSlow(uint32_t cycles);
    void ClockSlow();
    inline void UpdateIRQ() noexcept;
    inline bool HandleTimer1();
    inline bool HandleTimer2() noexcept;
    inline void HandleShiftRegister(bool timer2_underflowed) noexcept;

    [[nodiscard]] inline Byte GetEffectiveORB() const noexcept;
    [[nodiscard]] inline Word GetEffectiveT1C() const noexcept;
    [[nodiscard]] inline Word GetEffectiveT2C() const noexcept;
};

}  // namespace Hardware

namespace Hardware {

inline std::string VIA::GetName() const { return "VIA"; }

inline Hardware::Byte VIA::GetPortA() const noexcept { return (ira & ~ddra) | (ora & ddra); }
inline Hardware::Byte VIA::GetPortB() const noexcept { return (irb & ~ddrb) | (GetEffectiveORB() & ddrb); }
inline Hardware::Byte VIA::GetDDRB() const noexcept { return ddrb; }
inline Hardware::Byte VIA::GetT1L_L() const noexcept { return timer1.t1l_l; }
inline void VIA::SetInputA(Byte val) noexcept { ira = val; }

inline void VIA::SetPortBCallback(std::function<void(Byte)> callback) { port_b_callback = std::move(callback); }

inline void VIA::UpdateIRQ() noexcept {
    ifr = static_cast<Byte>((ifr & VIAConstants::kIfrMask) |
                            (((ifr & ier & VIAConstants::kIfrMask) != 0U) ? VIAConstants::kIfrIrq : 0x00U));
}

inline bool VIA::isIRQAsserted() const noexcept { return (ifr & VIAConstants::kIfrIrq) != 0U; }

inline Hardware::Byte VIA::GetEffectiveORB() const noexcept {
    if ((acr & VIAConstants::kAcrT1Pb7Out) != 0U) {
        return (orb & ~0x80U) | (timer1.t1_pb7_output ? 0x80U : 0U);
    }
    return orb;
}

inline Word VIA::GetEffectiveT1C() const noexcept {
    return static_cast<Word>(timer1.t1c - pendingCycles);
}

inline Word VIA::GetEffectiveT2C() const noexcept {
    return static_cast<Word>(timer2.t2c - (pendingCycles * static_cast<uint32_t>(t2Step)));
}

inline bool VIA::HandleTimer1() {
    auto res = timer1.Clock(acr);
    if (res.underflow) [[unlikely]] {
        if (res.interruptTriggered) {
            ifr |= VIAConstants::kIfrT1;
        }

        if (res.pb7Toggled && ((ddrb & 0x80U) != 0U)) {
            if (port_b_callback) {
                port_b_callback(GetPortB());
            }
        }

        UpdateIRQ();
    }
    return res.underflow;
}

inline bool VIA::HandleTimer2() noexcept {
    auto res = timer2.Clock(acr);
    if (res.interruptTriggered) {
        ifr |= VIAConstants::kIfrT2;
        UpdateIRQ();
    }
    return res.underflow;
}

inline void VIA::HandleShiftRegister(bool timer2_underflowed) noexcept {
    if (!shiftRegister.sr_active) {
        return;
    }

    auto res = shiftRegister.Clock(acr, timer2_underflowed, controlLines.cb2_in);
    if (res.cb1PulsePending) {
        controlLines.SetCB1Out(false);
        slowFlags |= SLOW_CB1_PULSE;
    }
    if (res.cb2Updated) {
        controlLines.SetCB2Out(res.cb2Out);
    }
    if (res.interruptTriggered) {
        ifr |= VIAConstants::kIfrSr;
        UpdateIRQ();
    }
}

inline void VIA::Clock() {
    if (++pendingCycles < cyclesUntilEvent) [[likely]] {
        return;
    }
    SyncAndClockSlow();
}

inline void VIA::Clock(uint32_t cycles) {
    if (cycles == 0U) [[unlikely]] {
        return;
    }
    if (cyclesUntilEvent == UINT32_MAX) [[likely]] {
        if (cycles < (UINT32_MAX - pendingCycles)) [[likely]] {
            pendingCycles += cycles;
            return;
        }
        ClockMultiSlow(cycles);
        return;
    }
    const uint32_t toEvent = (cyclesUntilEvent > pendingCycles) ? (cyclesUntilEvent - pendingCycles) : 1U;
    if (cycles < toEvent) [[likely]] {
        pendingCycles += cycles;
        return;
    }
    ClockMultiSlow(cycles);
}

}  // namespace Hardware
