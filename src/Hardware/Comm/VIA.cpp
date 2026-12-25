#include "Hardware/Comm/VIA.h"

namespace Hardware {

VIA::VIA() { Reset(); }

void VIA::Reset() {
    orb = 0;
    ora = 0;
    ddrb = 0;
    ddra = 0;
    acr = 0;
    pcr = 0;
    ifr = 0;
    ier = 0;

    timer1.Reset();
    timer2.Reset();
    shiftRegister.Reset();
    controlLines.Reset();

    ira = 0x00;
    irb = 0x00;
    ira_latched = 0;
    irb_latched = 0;
    ira_latch_full = false;
    irb_latch_full = false;
    pendingCycles = 0;
    slowFlags = 0;
    t2Step = 1;
    UpdateAnyActive();
}

Byte VIA::Read(Word address) {
    FlushPendingCycles();
    switch (static_cast<Register>(address & 0x0FU)) {
        case Register::ORB: {
            ifr &= static_cast<Byte>(~VIAControlLines::OnPortBRead(pcr));
            UpdateIRQ();
            
            Byte val = irb;
            if ((acr & 0x02) != 0 && irb_latch_full) {
                val = irb_latched;
            }
            irb_latch_full = false;
            return (val & ~ddrb) | (GetEffectiveORB() & ddrb);
        }
        case Register::ORA: {
            const auto res = controlLines.OnPortARead(pcr);
            ifr &= static_cast<Byte>(~res.ifrClearMask);
            UpdateIRQ();
            
            if (res.pulsePending) {
                slowFlags |= SLOW_CA2_PULSE;
                UpdateAnyActive();
            }
            
            Byte val = (ira & ~ddra) | (ora & ddra);
            if ((acr & 0x01) != 0 && ira_latch_full) {
                val = ira_latched;
            }
            ira_latch_full = false;
            return val;
        }
        case Register::DDRB:
            return ddrb;
        case Register::DDRA:
            return ddra;
        case Register::T1C_L:
            ifr &= ~0x40;
            UpdateIRQ();
            return timer1.ReadLow();
        case Register::T1C_H:
            return timer1.ReadHigh();
        case Register::T1L_L:
            return timer1.ReadLatchLow();
        case Register::T1L_H:
            return timer1.ReadLatchHigh();
        case Register::T2C_L:
            ifr &= ~0x20;
            UpdateIRQ();
            return timer2.ReadLow();
        case Register::T2C_H:
            return timer2.ReadHigh();
        case Register::SR:
            ifr &= ~0x04;
            {
                Byte val = shiftRegister.Read();
                UpdateAnyActive();
                UpdateIRQ();
                return val;
            }
        case Register::ACR:
            return acr;
        case Register::PCR:
            return pcr;
        case Register::IFR:
            return ifr;
        case Register::IER:
            return ier | 0x80;
        case Register::ORA_NH: {
            Byte val = (ira & ~ddra) | (ora & ddra);
            if ((acr & 0x01) != 0 && ira_latch_full) {
                val = ira_latched;
            }
            return val;
        }
        default:
            return 0;
    }
}

Byte VIA::ReadDirect(Word address) {
    switch (static_cast<Register>(address & 0x0FU)) {
        case Register::ORB: {
            Byte val = irb;
            if ((acr & 0x02) != 0 && irb_latch_full) {
                val = irb_latched;
            }
            return (val & ~ddrb) | (GetEffectiveORB() & ddrb);
        }
        case Register::ORA:
        case Register::ORA_NH: {
            Byte val = (ira & ~ddra) | (ora & ddra);
            if ((acr & 0x01) != 0 && ira_latch_full) {
                val = ira_latched;
            }
            return val;
        }
        case Register::DDRB:
            return ddrb;
        case Register::DDRA:
            return ddra;
        case Register::T1C_L:
            return static_cast<Byte>(static_cast<Word>(timer1.t1c - pendingCycles) & 0xFFU);
        case Register::T1C_H:
            return static_cast<Byte>(static_cast<Word>(timer1.t1c - pendingCycles) >> 8U);
        case Register::T1L_L:
            return timer1.ReadLatchLow();
        case Register::T1L_H:
            return timer1.ReadLatchHigh();
        case Register::T2C_L:
            return static_cast<Byte>(static_cast<Word>(timer2.t2c - (pendingCycles * static_cast<uint32_t>(t2Step))) & 0xFFU);
        case Register::T2C_H:
            return static_cast<Byte>(static_cast<Word>(timer2.t2c - (pendingCycles * static_cast<uint32_t>(t2Step))) >> 8U);
        case Register::SR:
            return shiftRegister.sr;
        case Register::ACR:
            return acr;
        case Register::PCR:
            return pcr;
        case Register::IFR:
            return ifr;
        case Register::IER:
            return ier | 0x80;
        default:
            return 0;
    }
}

void VIA::Write(Word address, Byte data) {
    FlushPendingCycles();
    switch (static_cast<Register>(address & 0x0FU)) {
        case Register::ORB: {
            Byte old_pins = (irb & ~ddrb) | (GetEffectiveORB() & ddrb);
            orb = data;
            irb_latch_full = false;
            Byte new_pins = (irb & ~ddrb) | (GetEffectiveORB() & ddrb);
            if (port_b_callback && (old_pins != new_pins)) {
                port_b_callback(new_pins);
            }
            const auto res = controlLines.OnPortBWrite(pcr);
            ifr &= static_cast<Byte>(~res.ifrClearMask);
            UpdateIRQ();
            
            if (res.pulsePending) {
                slowFlags |= SLOW_CB2_PULSE;
                UpdateAnyActive();
            }
            break;
        }
        case Register::ORA: {
            ora = data;
            ira_latch_full = false;
            const auto res = controlLines.OnPortAWrite(pcr);
            ifr &= static_cast<Byte>(~res.ifrClearMask);
            UpdateIRQ();

            if (res.pulsePending) {
                slowFlags |= SLOW_CA2_PULSE;
                UpdateAnyActive();
            }
            break;
        }
        case Register::DDRB: {
            Byte old_pins = (irb & ~ddrb) | (GetEffectiveORB() & ddrb);
            ddrb = data;
            Byte new_pins = (irb & ~ddrb) | (GetEffectiveORB() & ddrb);
            if (port_b_callback && (old_pins != new_pins)) {
                port_b_callback(new_pins);
            }
            break;
        }
        case Register::DDRA:
            ddra = data;
            break;
        case Register::T1C_L:
            timer1.WriteCounterLow(data);
            break;
        case Register::T1C_H:
            timer1.WriteCounterHigh(data);
            ifr &= ~0x40;
            UpdateAnyActive();
            if (((acr & 0x80) != 0) && ((ddrb & 0x80) != 0)) {
                if (port_b_callback) {
                    port_b_callback((irb & ~ddrb) | (GetEffectiveORB() & ddrb));
                }
            }
            UpdateIRQ();
            break;
        case Register::T1L_L:
            timer1.WriteLatchLow(data);
            break;
        case Register::T1L_H:
            timer1.WriteLatchHigh(data);
            ifr &= ~0x40;
            UpdateIRQ();
            break;
        case Register::T2C_L:
            timer2.WriteLow(data);
            break;
        case Register::T2C_H:
            timer2.WriteHigh(data);
            ifr &= ~0x20;
            UpdateAnyActive();
            UpdateIRQ();
            break;
        case Register::SR:
            shiftRegister.Write(data);
            ifr &= ~0x04;
            UpdateAnyActive();
            UpdateIRQ();
            break;
        case Register::ACR: {
            Byte old_acr = acr;
            Byte old_pins = (irb & ~ddrb) | (GetEffectiveORB() & ddrb);
            acr = data;
            t2Step = ((acr & 0x20) == 0) ? 1 : 0;
            Byte new_pins = (irb & ~ddrb) | (GetEffectiveORB() & ddrb);
            if (port_b_callback && (old_pins != new_pins)) {
                port_b_callback(new_pins);
            }
            UpdateAnyActive();
            if ((old_acr & 0x01) != 0 && (acr & 0x01) == 0) {
                ira_latch_full = false;
            }
            if ((old_acr & 0x02) != 0 && (acr & 0x02) == 0) {
                irb_latch_full = false;
            }
            break;
        }
        case Register::PCR: {
            pcr = data;
            controlLines.ApplyPCR(pcr);
            break;
        }
        case Register::IFR:
            ifr &= ~(data & 0x7F);
            UpdateIRQ();
            break;
        case Register::IER:
            if ((data & 0x80) != 0) {
                ier |= (data & 0x7F);
            } else {
                ier &= ~(data & 0x7F);
            }
            ier &= 0x7F;
            UpdateIRQ();
            break;
        case Register::ORA_NH:
            ora = data;
            break;
        default:
            break;
    }
}

void VIA::SyncAndClockSlow() {
    if (cyclesUntilEvent == UINT32_MAX) [[unlikely]] {
        FlushPendingCycles();
        return;
    }
    if (pendingCycles > 0U) {
        --pendingCycles;
    }
    FlushPendingCycles();
    ClockSlow();
}

void VIA::ClockMultiSlow(uint32_t cycles) {
    while (cycles > 0U) {
        if (cyclesUntilEvent == UINT32_MAX) {
            FlushPendingCycles();
            timer1.t1c = static_cast<Word>(timer1.t1c - cycles);
            timer2.t2c = static_cast<Word>(timer2.t2c - (cycles * static_cast<uint32_t>(t2Step)));
            return;
        }
        const uint32_t toEvent = (cyclesUntilEvent > pendingCycles) ? (cyclesUntilEvent - pendingCycles) : 1U;
        if (cycles < toEvent) {
            pendingCycles += cycles;
            return;
        }
        pendingCycles += (toEvent - 1U);
        FlushPendingCycles();
        ClockSlow();
        cycles -= toEvent;
    }
}

void VIA::ClockSlow() {
    bool need_update = false;
    if ((slowFlags & SLOW_PULSE_MASK) != 0) [[unlikely]] {
        if ((slowFlags & SLOW_CA2_PULSE) != 0) {
            UpdateCA2Output(true);
        }
        if ((slowFlags & SLOW_CB1_PULSE) != 0) {
            UpdateCB1Output(true);
        }
        if ((slowFlags & SLOW_CB2_PULSE) != 0) {
            UpdateCB2Output(true);
        }
        slowFlags &= static_cast<uint8_t>(~SLOW_PULSE_MASK);
        need_update = true;
    }

    const bool t1_underflowed = HandleTimer1();
    const bool t2_underflowed = HandleTimer2();
    if (((slowFlags & SLOW_SR_ACTIVE) != 0U) || (t2_underflowed && shiftRegister.sr_active)) [[unlikely]] {
        HandleShiftRegister(t2_underflowed);
        need_update = true;
    }
    if (need_update || t1_underflowed || t2_underflowed) [[unlikely]] {
        UpdateAnyActive();
    } else {
        RecalculateNextEvent();
    }
}

void VIA::SetCA1(bool val) {
    const auto res = controlLines.OnCA1(pcr, val);
    if (res.activeEdge) {
        if ((acr & 0x01) != 0) {
            ira_latched = (ira & ~ddra) | (ora & ddra);
            ira_latch_full = true;
        }
        ifr |= 0x02;
        UpdateIRQ();
    }
}

void VIA::SetCA2(bool val) {
    if (controlLines.OnCA2(pcr, val)) {
        ifr |= 0x01;
        UpdateIRQ();
    }
}

void VIA::SetInputB(Byte val) {
    FlushPendingCycles();
    if (((acr & 0x20) != 0)) {
        bool old_pb6 = (irb & 0x40) != 0;
        bool new_pb6 = (val & 0x40) != 0;

        if (old_pb6 && !new_pb6) {
            auto res = timer2.PulsePB6(acr);
            if (res.underflow) {
                if (res.interruptTriggered) {
                    ifr |= 0x20;
                    UpdateIRQ();
                }
                HandleShiftRegister(true);
                UpdateAnyActive();
            }
        }
    }

    irb = val;
}

void VIA::SetCB1(bool val) {
    const auto res = controlLines.OnCB1(pcr, val);
    if (res.activeEdge) {
        if ((acr & 0x02) != 0) {
            irb_latched = irb;
            irb_latch_full = true;
        }
        ifr |= 0x10;
        
        if (shiftRegister.sr_active) {
            auto srRes = shiftRegister.ShiftExternalCB1(acr, controlLines.cb2_in);
            if (srRes.cb2Updated) {
                UpdateCB2Output(srRes.cb2Out);
            }
            if (srRes.interruptTriggered) {
                FlushPendingCycles();
                ifr |= 0x04;
                UpdateAnyActive();
            }
        }
        UpdateIRQ();
    }
}

void VIA::SetCB2(bool val) {
    if (controlLines.OnCB2(pcr, val)) {
        ifr |= 0x08;
        UpdateIRQ();
    }
}

bool VIA::SaveState(std::ostream& out) const {
    ISerializable::Serialize(out, orb);
    ISerializable::Serialize(out, ora);
    ISerializable::Serialize(out, ddrb);
    ISerializable::Serialize(out, ddra);
    ISerializable::Serialize(out, timer1.t1l_l);
    ISerializable::Serialize(out, timer1.t1l_h);
    ISerializable::Serialize(out, shiftRegister.sr);
    ISerializable::Serialize(out, acr);
    ISerializable::Serialize(out, pcr);
    ISerializable::Serialize(out, ifr);
    ISerializable::Serialize(out, ier);
    const auto effectiveT1c = static_cast<Word>(timer1.t1c - pendingCycles);
    const auto effectiveT2c = static_cast<Word>(timer2.t2c - (pendingCycles * static_cast<uint32_t>(t2Step)));
    ISerializable::Serialize(out, effectiveT1c);
    ISerializable::Serialize(out, timer1.t1l);
    ISerializable::Serialize(out, effectiveT2c);
    ISerializable::Serialize(out, timer2.t2l);
    ISerializable::Serialize(out, timer1.t1Active);
    ISerializable::Serialize(out, timer2.t2_interrupt_armed);
    ISerializable::Serialize(out, timer1.t1_pb7_output);
    ISerializable::Serialize(out, ira);
    ISerializable::Serialize(out, irb);
    ISerializable::Serialize(out, controlLines.ca1_in);
    ISerializable::Serialize(out, controlLines.ca2_in);
    ISerializable::Serialize(out, controlLines.cb1_in);
    ISerializable::Serialize(out, controlLines.cb2_in);
    ISerializable::Serialize(out, shiftRegister.sr_cnt);
    ISerializable::Serialize(out, shiftRegister.sr_active);
    ISerializable::Serialize(out, shiftRegister.sr_out_cb2);
    ISerializable::Serialize(out, ira_latched);
    ISerializable::Serialize(out, irb_latched);
    ISerializable::Serialize(out, ira_latch_full);
    ISerializable::Serialize(out, irb_latch_full);
    ISerializable::Serialize(out, controlLines.ca2_out);
    ISerializable::Serialize(out, controlLines.cb1_out);
    ISerializable::Serialize(out, controlLines.cb2_out);
    const bool ca2_pulse_pending = (slowFlags & SLOW_CA2_PULSE) != 0;
    const bool cb1_pulse_pending = (slowFlags & SLOW_CB1_PULSE) != 0;
    const bool cb2_pulse_pending = (slowFlags & SLOW_CB2_PULSE) != 0;
    ISerializable::Serialize(out, ca2_pulse_pending);
    ISerializable::Serialize(out, cb1_pulse_pending);
    ISerializable::Serialize(out, cb2_pulse_pending);
    return out.good();
}

bool VIA::LoadState(std::istream& inStream) {
    ISerializable::Deserialize(inStream, orb);
    ISerializable::Deserialize(inStream, ora);
    ISerializable::Deserialize(inStream, ddrb);
    ISerializable::Deserialize(inStream, ddra);
    ISerializable::Deserialize(inStream, timer1.t1l_l);
    ISerializable::Deserialize(inStream, timer1.t1l_h);
    ISerializable::Deserialize(inStream, shiftRegister.sr);
    ISerializable::Deserialize(inStream, acr);
    ISerializable::Deserialize(inStream, pcr);
    ISerializable::Deserialize(inStream, ifr);
    ISerializable::Deserialize(inStream, ier);
    ISerializable::Deserialize(inStream, timer1.t1c);
    ISerializable::Deserialize(inStream, timer1.t1l);
    ISerializable::Deserialize(inStream, timer2.t2c);
    ISerializable::Deserialize(inStream, timer2.t2l);
    ISerializable::Deserialize(inStream, timer1.t1Active);
    ISerializable::Deserialize(inStream, timer2.t2_interrupt_armed);
    ISerializable::Deserialize(inStream, timer1.t1_pb7_output);
    ISerializable::Deserialize(inStream, ira);
    ISerializable::Deserialize(inStream, irb);
    ISerializable::Deserialize(inStream, controlLines.ca1_in);
    ISerializable::Deserialize(inStream, controlLines.ca2_in);
    ISerializable::Deserialize(inStream, controlLines.cb1_in);
    ISerializable::Deserialize(inStream, controlLines.cb2_in);
    ISerializable::Deserialize(inStream, shiftRegister.sr_cnt);
    ISerializable::Deserialize(inStream, shiftRegister.sr_active);
    ISerializable::Deserialize(inStream, shiftRegister.sr_out_cb2);
    ISerializable::Deserialize(inStream, ira_latched);
    ISerializable::Deserialize(inStream, irb_latched);
    ISerializable::Deserialize(inStream, ira_latch_full);
    ISerializable::Deserialize(inStream, irb_latch_full);
    ISerializable::Deserialize(inStream, controlLines.ca2_out);
    ISerializable::Deserialize(inStream, controlLines.cb1_out);
    ISerializable::Deserialize(inStream, controlLines.cb2_out);
    bool ca2_pulse_pending = false;
    bool cb1_pulse_pending = false;
    bool cb2_pulse_pending = false;
    ISerializable::Deserialize(inStream, ca2_pulse_pending);
    ISerializable::Deserialize(inStream, cb1_pulse_pending);
    ISerializable::Deserialize(inStream, cb2_pulse_pending);
    slowFlags = static_cast<uint8_t>(
        (ca2_pulse_pending ? SLOW_CA2_PULSE : 0U) |
        (cb1_pulse_pending ? SLOW_CB1_PULSE : 0U) |
        (cb2_pulse_pending ? SLOW_CB2_PULSE : 0U));
    pendingCycles = 0;
    t2Step = ((acr & 0x20) == 0) ? 1 : 0;
    UpdateAnyActive();
    UpdateIRQ();
    return inStream.good();
}

}  // namespace Hardware
