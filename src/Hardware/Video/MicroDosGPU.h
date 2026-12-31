#pragma once

#include <array>
#include <cstddef>
#include <iostream>
#include <memory>
#include <span>
#include <string>

#include "Hardware/Video/GPU.h"
#include "Hardware/Video/MouseBlankingArbiter.h"

namespace Hardware {

class MicroDosGPU final : public GPU {
   public:
    static constexpr size_t MEMORY_SIZE = 0x2000;
    static constexpr Word MOUSE_BTNS_OFFSET = 0x1FF0U;
    static constexpr Word MOUSE_X_OFFSET = 0x1FF1U;
    static constexpr Word MOUSE_Y_OFFSET = 0x1FF2U;

    static constexpr Byte MOUSE_BTN_LEFT = 0x01U;
    static constexpr Byte MOUSE_BTN_RIGHT = 0x02U;
    static constexpr Byte MOUSE_BTN_MIDDLE = 0x04U;

    MicroDosGPU();

    [[nodiscard]] bool BlocksCPU() const override { return false; }
    [[nodiscard]] std::string GetName() const override { return "microDOS-GPU"; }

    void Reset() override;
    inline void Clock() noexcept override;
    void LoadVRAM(std::span<const uint8_t> data) noexcept override;

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inputStream) override;

    inline void Write(Word addr, Byte val) override;
    inline void WriteDirect(Word addr, Byte val) override;
    inline Byte Read(Word addr) override;
    inline Byte ReadDirect(Word addr) override;

    void UpdateHostMouse(Byte targetX, Byte targetY, Byte buttons) noexcept;

    [[nodiscard]] const PS2MouseController& GetMouse() const noexcept { return mouseArbiter.GetMouse(); }
    [[nodiscard]] PS2MouseController& GetMouse() noexcept { return mouseArbiter.GetMouse(); }
    [[nodiscard]] uint8_t GetBurstStep() const noexcept { return mouseArbiter.GetBurstStep(); }
    [[nodiscard]] Word GetFpgaAddr() const noexcept { return mouseArbiter.GetFpgaAddr(); }
    [[nodiscard]] Byte GetFpgaData() const noexcept { return mouseArbiter.GetFpgaData(); }
    [[nodiscard]] bool GetFpgaRw() const noexcept { return mouseArbiter.GetFpgaRw(); }

    [[nodiscard]] const std::array<Byte, MEMORY_SIZE>& GetExtraRAM() const { return *extraRam; }
    [[nodiscard]] std::array<Byte, MEMORY_SIZE>& GetExtraRAM() { return *extraRam; }

   private:
    [[gnu::noinline, gnu::cold]] void ClockMouseSlowPath() noexcept;

    MouseBlankingArbiter mouseArbiter;

    std::unique_ptr<std::array<Byte, MEMORY_SIZE>> extraRam;
};

inline void MicroDosGPU::Clock() noexcept {
    GPU::Clock();
    if (mouseArbiter.NeedsClock(IsInBlankingInterval())) [[unlikely]] {
        ClockMouseSlowPath();
    }
}

inline void MicroDosGPU::Write(Word addr, Byte val) {
    Byte pixelXAddr = 0;
    Byte pixelYAddr = 0;
    if (DecodeVramCoords(addr, pixelXAddr, pixelYAddr)) [[likely]] {
        GetVRAM()[pixelYAddr][pixelXAddr] = val;
        SetVRAMDirty();
    } else if (addr < MEMORY_SIZE) {
        (*extraRam)[addr] = val;
    }
}

inline void MicroDosGPU::WriteDirect(Word addr, Byte val) {
    Write(addr, val);
}

inline Hardware::Byte MicroDosGPU::Read(Word addr) {
    Byte pixelXAddr = 0;
    Byte pixelYAddr = 0;
    if (DecodeVramCoords(addr, pixelXAddr, pixelYAddr)) {
        return GetVRAM()[pixelYAddr][pixelXAddr];
    }
    return (addr < MEMORY_SIZE) ? (*extraRam)[addr] : 0;
}

inline Hardware::Byte MicroDosGPU::ReadDirect(Word addr) {
    return Read(addr);
}

}  // namespace Hardware

