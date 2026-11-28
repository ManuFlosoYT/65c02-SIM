#pragma once

#include <functional>

#include "Hardware/Core/IBusDevice.h"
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

    [[nodiscard]] const VIATimer1& GetTimer1() const noexcept { return timer1; }
    [[nodiscard]] VIATimer1& GetTimer1() noexcept { return timer1; }
    [[nodiscard]] const VIATimer2& GetTimer2() const noexcept { return timer2; }
    [[nodiscard]] VIATimer2& GetTimer2() noexcept { return timer2; }
    [[nodiscard]] const VIAShiftRegister& GetShiftRegister() const noexcept { return shiftRegister; }
    [[nodiscard]] VIAShiftRegister& GetShiftRegister() noexcept { return shiftRegister; }

    inline void SetInputA(Byte val) noexcept;
    void SetInputB(Byte val);
    void SetCA1(bool val);
    void SetCA2(bool val);
    void SetCB1(bool val);
    void SetCB2(bool val);

    [[nodiscard]] inline bool GetCA1() const noexcept { return ca1_in; }
    [[nodiscard]] inline bool GetCA2() const noexcept { return (((pcr >> 1) & 0x07) >= 4) ? ca2_out : ca2_in; }
    [[nodiscard]] inline bool GetCB1() const noexcept {
        Byte m = (acr >> 2) & 0x07;
        return (((0x76U >> m) & 1U) != 0) ? cb1_out : cb1_in;
    }
    [[nodiscard]] inline bool GetCB2() const noexcept { Byte m = (acr >> 2) & 0x07; return (m != 0) ? shiftRegister.sr_out_cb2 : (((pcr >> 5) & 0x07) >= 4 ? cb2_out : cb2_in); }

    inline void Clock();
    inline void Clock(uint32_t cycles);
    [[nodiscard]] inline bool isIRQAsserted() const noexcept;
    [[nodiscard]] bool IsIdle() const noexcept { return !anyActive; }

   private:
    static constexpr uint8_t SLOW_CA2_PULSE = 0x01;
    static constexpr uint8_t SLOW_CB1_PULSE = 0x02;
    static constexpr uint8_t SLOW_CB2_PULSE = 0x04;
    static constexpr uint8_t SLOW_SR_ACTIVE = 0x08;
    static constexpr uint8_t SLOW_PULSE_MASK = SLOW_CA2_PULSE | SLOW_CB1_PULSE | SLOW_CB2_PULSE;

    // Hot timers and scalar registers packed into Cache Line 0 before port_b_callback
    VIATimer1 timer1;
    VIATimer2 timer2;
    VIAShiftRegister shiftRegister;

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
    bool ca1_in = true;
    bool ca2_in = true;
    bool cb1_in = true;
    bool cb2_in = true;
    bool ca2_out = true;
    bool cb1_out = true;
    bool cb2_out = true;

    std::function<void(Byte)> port_b_callback;

    void UpdateAnyActive() noexcept {
        Byte sr_mode = (acr >> 2) & 0x07;
        bool t2_sr_reload = ((0x32U >> sr_mode) & 1U) != 0;
        if (shiftRegister.sr_active) {
            slowFlags |= SLOW_SR_ACTIVE;
        } else {
            slowFlags &= static_cast<uint8_t>(~SLOW_SR_ACTIVE);
        }
        anyActive = timer1.t1Active || ((acr & 0xC0) != 0) || timer2.t2_interrupt_armed || t2_sr_reload ||
                    slowFlags != 0;
    }

    void ClockSlow();
    inline void UpdateIRQ() noexcept;
    inline bool HandleTimer1();
    inline bool HandleTimer2() noexcept;
    inline void HandleShiftRegister(bool timer2_underflowed) noexcept;

    inline void UpdateCA2Output(bool val) noexcept;
    inline void UpdateCB1Output(bool val) noexcept;
    inline void UpdateCB2Output(bool val) noexcept;

    [[nodiscard]] inline Byte GetEffectiveORB() const noexcept;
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

inline void VIA::UpdateCA2Output(bool val) noexcept { ca2_out = val; }

inline void VIA::UpdateCB1Output(bool val) noexcept { cb1_out = val; }

inline void VIA::UpdateCB2Output(bool val) noexcept { cb2_out = val; }

inline void VIA::UpdateIRQ() noexcept {
    ifr = static_cast<Byte>((ifr & 0x7F) | (((ifr & ier & 0x7F) != 0) ? 0x80 : 0x00));
}

inline bool VIA::isIRQAsserted() const noexcept { return (ifr & 0x80) != 0; }

inline Hardware::Byte VIA::GetEffectiveORB() const noexcept {
    if ((acr & 0x80) != 0) {
        return (orb & ~0x80) | (timer1.t1_pb7_output ? 0x80 : 0);
    }
    return orb;
}

inline bool VIA::HandleTimer1() {
    auto res = timer1.Clock(acr);
    if (res.underflow) [[unlikely]] {
        if (res.interruptTriggered) {
            ifr |= 0x40;
        }

        if (res.pb7Toggled && ((ddrb & 0x80) != 0)) {
            if (port_b_callback) {
                port_b_callback((irb & ~ddrb) | (GetEffectiveORB() & ddrb));
            }
        }

        UpdateIRQ();
    }
    return res.underflow;
}

inline bool VIA::HandleTimer2() noexcept {
    auto res = timer2.Clock(acr);
    if (res.interruptTriggered) {
        ifr |= 0x20;
        UpdateIRQ();
    }
    return res.underflow;
}

inline void VIA::HandleShiftRegister(bool timer2_underflowed) noexcept {
    if (!shiftRegister.sr_active) {
        return;
    }

    auto res = shiftRegister.Clock(acr, timer2_underflowed, cb2_in);
    if (res.cb1PulsePending) {
        UpdateCB1Output(false);
        slowFlags |= SLOW_CB1_PULSE;
    }
    if (res.cb2Updated) {
        UpdateCB2Output(res.cb2Out);
    }
    if (res.interruptTriggered) {
        ifr |= 0x04;
        UpdateIRQ();
    }
}

inline void VIA::Clock() {
    if (!anyActive || (slowFlags == 0 && timer1.t1c > 0 && (t2Step == 0 || timer2.t2c > 0))) [[likely]] {
        timer1.t1c--;
        timer2.t2c -= t2Step;
        return;
    }
    ClockSlow();
}

inline void VIA::Clock(uint32_t cycles) {
    while (cycles > 0) {
        if (!anyActive) [[likely]] {
            timer1.t1c = static_cast<Word>(timer1.t1c - cycles);
            timer2.t2c = static_cast<Word>(timer2.t2c - (cycles * static_cast<uint32_t>(t2Step)));
            return;
        }
        if (slowFlags == 0 && timer1.t1c > 0 && (t2Step == 0 || timer2.t2c > 0)) [[likely]] {
            uint32_t step = cycles;
            if (timer1.t1c < step) {
                step = timer1.t1c;
            }
            if (t2Step != 0 && timer2.t2c < step) {
                step = timer2.t2c;
            }
            timer1.t1c = static_cast<Word>(timer1.t1c - step);
            timer2.t2c = static_cast<Word>(timer2.t2c - (step * static_cast<uint32_t>(t2Step)));
            cycles -= step;
            if (cycles == 0) {
                return;
            }
        }
        ClockSlow();
        --cycles;
    }
}

}  // namespace Hardware
