#include "Hardware/Comm/ACIA.h"

namespace Hardware {

ACIA::ACIA() { Reset(); }

void ACIA::Reset() {
    txData = 0;
    rxData = 0;
    STATUS = ACIA_STATUS_TDRE;
    CMD = 0;
    CTRL = 0;
    
    shiftRegisterTicks = 0;
    cachedFrameTicks = 0;
    cachedIps = 0;
    shiftRegisterData = 0;
    active = false;
    isShifting = false;
    echoPending = false;
    echoByte = 0;

    dcdState = false;
    dsrState = false;
    dcdInterrupt = false;
    dsrInterrupt = false;
}

void ACIA::ClockSlow(int ips) {
    if (isShifting) {
        if (shiftRegisterTicks <= 0) {
            if (outputCallback) {
                outputCallback(static_cast<char>(shiftRegisterData));
            }
            isShifting = false;
        }
    }

    if (!isShifting) {
        bool startShift = false;
        if (echoPending) {
            shiftRegisterData = echoByte;
            echoPending = false;
            startShift = true;
        } else if ((CMD & ACIA_CMD_ECHO) == 0 && (CMD & ACIA_CMD_DTR) != 0) {
            if ((STATUS & ACIA_STATUS_TDRE) == 0) {
                shiftRegisterData = txData;
                startShift = true;
                STATUS |= ACIA_STATUS_TDRE;
                UpdateIRQ();
            }
        }

        if (startShift) {
            isShifting = true;
            if (cachedIps != ips || cachedFrameTicks <= 0) [[unlikely]] {
                int baud = GetBaudRate();
                if (baud <= 0) {
                    baud = 115200;
                }
                int ticks = static_cast<int>((static_cast<int64_t>(ips) * GetFrameBits()) / baud);
                cachedFrameTicks = (ticks <= 0) ? 1 : ticks;
                cachedIps = ips;
            }
            shiftRegisterTicks = cachedFrameTicks;
        }
    }

    UpdateActive();
}

void ACIA::Write(Word address, Byte data) {
    switch (static_cast<Register>(address & 0x03U)) {
        case Register::Data:
            txData = data;
            STATUS &= ~ACIA_STATUS_TDRE;
            UpdateActive();
            UpdateIRQ();
            break;
        case Register::Status:
            // 6551 programmed reset on status write
            CMD &= ACIA_CMD_RESET_KEEP_MASK;
            STATUS &= ~(ACIA_STATUS_IRQ | ACIA_STATUS_OVRN | ACIA_STATUS_PE | ACIA_STATUS_FE | ACIA_STATUS_RDRF);
            STATUS |= ACIA_STATUS_TDRE;
            cachedFrameTicks = 0;
            cachedIps = 0;
            UpdateActive();
            UpdateIRQ();
            break;
        case Register::Cmd:
            CMD = data;
            cachedFrameTicks = 0;
            cachedIps = 0;
            UpdateActive();
            UpdateIRQ();
            break;
        case Register::Ctrl:
            CTRL = data;
            cachedFrameTicks = 0;
            cachedIps = 0;
            UpdateActive();
            break;
        default:
            break;
    }
}

void ACIA::ReceiveData(Byte data) {
    if ((CMD & ACIA_CMD_DTR) == 0) return;

    if ((CMD & ACIA_CMD_ECHO) != 0) {
        echoPending = true;
        echoByte = data;
        UpdateActive();
    }

    if ((STATUS & ACIA_STATUS_RDRF) != 0) {
        STATUS |= ACIA_STATUS_OVRN;
    }
    rxData = data;
    STATUS |= ACIA_STATUS_RDRF;

    UpdateIRQ();
}

bool ACIA::SaveState(std::ostream& out) const {
    ISerializable::Serialize(out, txData);
    ISerializable::Serialize(out, rxData);
    ISerializable::Serialize(out, STATUS);
    ISerializable::Serialize(out, CMD);
    ISerializable::Serialize(out, CTRL);
    ISerializable::Serialize(out, shiftRegisterTicks);
    ISerializable::Serialize(out, shiftRegisterData);
    ISerializable::Serialize(out, isShifting);
    ISerializable::Serialize(out, echoPending);
    ISerializable::Serialize(out, echoByte);
    ISerializable::Serialize(out, dcdState);
    ISerializable::Serialize(out, dsrState);
    ISerializable::Serialize(out, dcdInterrupt);
    ISerializable::Serialize(out, dsrInterrupt);
    return out.good();
}

bool ACIA::LoadState(std::istream& inStream) {
    ISerializable::Deserialize(inStream, txData);
    ISerializable::Deserialize(inStream, rxData);
    ISerializable::Deserialize(inStream, STATUS);
    ISerializable::Deserialize(inStream, CMD);
    ISerializable::Deserialize(inStream, CTRL);
    ISerializable::Deserialize(inStream, shiftRegisterTicks);
    ISerializable::Deserialize(inStream, shiftRegisterData);
    ISerializable::Deserialize(inStream, isShifting);
    ISerializable::Deserialize(inStream, echoPending);
    ISerializable::Deserialize(inStream, echoByte);
    ISerializable::Deserialize(inStream, dcdState);
    ISerializable::Deserialize(inStream, dsrState);
    ISerializable::Deserialize(inStream, dcdInterrupt);
    ISerializable::Deserialize(inStream, dsrInterrupt);
    if (!isShifting) {
        shiftRegisterTicks = 0;
    }
    cachedFrameTicks = 0;
    cachedIps = 0;
    UpdateActive();
    return inStream.good();
}

}  // namespace Hardware
