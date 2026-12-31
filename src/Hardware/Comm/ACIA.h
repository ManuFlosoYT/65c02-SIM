#pragma once

#include <cstdint>
#include <functional>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Comm/ACIAFrameConfig.h"

namespace Hardware {

constexpr Byte ACIA_STATUS_IRQ  = 0x80;
constexpr Byte ACIA_STATUS_DSR  = 0x40;
constexpr Byte ACIA_STATUS_DCD  = 0x20;
constexpr Byte ACIA_STATUS_TDRE = 0x10;
constexpr Byte ACIA_STATUS_RDRF = 0x08;
constexpr Byte ACIA_STATUS_OVRN = 0x04;
constexpr Byte ACIA_STATUS_FE   = 0x02;
constexpr Byte ACIA_STATUS_PE   = 0x01;

constexpr Byte ACIA_CMD_ECHO    = 0x10;
constexpr Byte ACIA_CMD_TX_IRQ_MASK = 0x0C;
constexpr Byte ACIA_CMD_TX_IRQ_ENABLED = 0x04;
constexpr Byte ACIA_CMD_RX_IRQ_DISABLE = 0x02;
constexpr Byte ACIA_CMD_DTR     = 0x01;
constexpr Byte ACIA_CMD_RESET_KEEP_MASK = 0xE0;

class ACIA final : public IBusDevice {
   public:
    ACIA();
    void Reset() override;
    void ReceiveData(Byte data);

    inline Byte Read(Word address) override;
    inline Byte ReadDirect(Word address) override;
    void Write(Word address, Byte data) override;
    [[nodiscard]] inline std::string GetName() const override;

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;

    void SetOutputCallback(std::function<void(char)> callback);

    [[nodiscard]] bool HasIRQ() const noexcept { return (STATUS & ACIA_STATUS_IRQ) != 0; }
    [[nodiscard]] inline bool CanReceive() const noexcept;
    [[nodiscard]] inline int GetBaudRate() const noexcept { return ACIAFrameConfig::CalculateBaudRate(CTRL); }
    [[nodiscard]] inline int GetFrameBits() const noexcept { return ACIAFrameConfig::CalculateFrameBits(CTRL, CMD); }

    [[nodiscard]] inline bool GetTxPin() const noexcept { return !isShifting || ((shiftRegisterData & 0x01) != 0); }
    [[nodiscard]] inline bool GetRxPin() const noexcept { return true; }
    [[nodiscard]] inline Byte GetTxData() const noexcept { return txData; }
    [[nodiscard]] inline Byte GetRxData() const noexcept { return rxData; }

    inline void Clock(int ips = kDefaultCpuClockHz) noexcept;
    inline void Clock(uint32_t cycles, int ips) noexcept;
    [[nodiscard]] inline uint32_t GetSafeSkipCycles() const noexcept;
    [[nodiscard]] inline bool IsIdle() const noexcept;

   private:
    enum class Register : Byte { Data = 0, Status = 1, Cmd = 2, Ctrl = 3 };

    void ClockSlow(int ips);
    inline void UpdateIRQ() noexcept;
    inline void UpdateActive() noexcept;

    // Hot timing and status scalars packed in Cache Line 0 before outputCallback
    int shiftRegisterTicks = 0;
    int cachedFrameTicks = 0;
    int cachedIps = 0;

    bool active = false;
    bool isShifting = false;
    bool echoPending = false;
    Byte STATUS = ACIA_STATUS_TDRE;
    Byte CMD = 0;
    Byte CTRL = 0;
    Byte txData = 0;
    Byte rxData = 0;
    Byte shiftRegisterData = 0;
    Byte echoByte = 0;

    bool dcdState = false;
    bool dsrState = false;
    bool dcdInterrupt = false;
    bool dsrInterrupt = false;

    std::function<void(char)> outputCallback;
};

}  // namespace Hardware

namespace Hardware {

inline std::string ACIA::GetName() const { return "ACIA"; }

inline void ACIA::SetOutputCallback(std::function<void(char)> callback) { outputCallback = std::move(callback); }

inline bool ACIA::CanReceive() const noexcept {
    return ((CMD & ACIA_CMD_DTR) != 0) && ((STATUS & ACIA_STATUS_RDRF) == 0);
}

inline void ACIA::UpdateIRQ() noexcept {
    const unsigned rxIrq = static_cast<unsigned>((STATUS & ACIA_STATUS_RDRF) != 0) &
                           static_cast<unsigned>((CMD & ACIA_CMD_RX_IRQ_DISABLE) == 0);
    const unsigned txIrq = static_cast<unsigned>((STATUS & ACIA_STATUS_TDRE) != 0) &
                           static_cast<unsigned>((CMD & ACIA_CMD_TX_IRQ_MASK) == ACIA_CMD_TX_IRQ_ENABLED);
    const unsigned irq = rxIrq | txIrq | static_cast<unsigned>(dcdInterrupt) | static_cast<unsigned>(dsrInterrupt);
    STATUS = static_cast<Byte>((STATUS & ~ACIA_STATUS_IRQ) | (irq != 0U ? ACIA_STATUS_IRQ : 0U));
}

inline void ACIA::UpdateActive() noexcept {
    const bool txPending = ((STATUS & ACIA_STATUS_TDRE) == 0) && ((CMD & ACIA_CMD_DTR) != 0) && ((CMD & ACIA_CMD_ECHO) == 0);
    active = isShifting || echoPending || txPending;
}

inline Hardware::Byte ACIA::Read(Word address) {
    switch (static_cast<Register>(address & 0x03U)) {
        case Register::Data:
            STATUS &= ~ACIA_STATUS_RDRF;
            UpdateIRQ();
            return rxData;
        case Register::Status: {
            Byte ret = STATUS;
            dcdInterrupt = false;
            dsrInterrupt = false;
            UpdateIRQ();
            return ret;
        }
        case Register::Cmd:
            return CMD;
        case Register::Ctrl:
            return CTRL;
        default:
            return 0;
    }
}

inline Hardware::Byte ACIA::ReadDirect(Word address) {
    switch (static_cast<Register>(address & 0x03U)) {
        case Register::Data:
            return rxData;
        case Register::Status:
            return STATUS;
        case Register::Cmd:
            return CMD;
        case Register::Ctrl:
            return CTRL;
        default:
            return 0;
    }
}

inline uint32_t ACIA::GetSafeSkipCycles() const noexcept {
    if (!active) {
        return UINT32_MAX;
    }
    if (isShifting && shiftRegisterTicks > 1) {
        return static_cast<uint32_t>(shiftRegisterTicks - 1);
    }
    return 0U;
}

inline bool ACIA::IsIdle() const noexcept {
    return !active;
}

inline void ACIA::Clock(int ips) noexcept {
    if (!active) [[likely]] {
        return;
    }
    if (isShifting && --shiftRegisterTicks > 0) [[likely]] {
        return;
    }
    ClockSlow(ips);
}

inline void ACIA::Clock(uint32_t cycles, int ips) noexcept {
    if (!active) [[likely]] {
        return;
    }
    while (cycles > 0 && active) {
        if (isShifting && shiftRegisterTicks > 0) {
            const uint32_t avail = static_cast<uint32_t>(shiftRegisterTicks);
            if (cycles < avail) {
                shiftRegisterTicks -= static_cast<int>(cycles);
                return;
            }
            cycles -= avail;
            shiftRegisterTicks = 0;
            ClockSlow(ips);
            continue;
        }
        ClockSlow(ips);
        --cycles;
    }
}

}  // namespace Hardware
