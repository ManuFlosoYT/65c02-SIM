#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <iostream>
#include <span>

#include "Hardware/Comm/PS2MouseController.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/MemoryMap.h"

namespace Hardware {

class MouseBlankingArbiter {
   public:
    MouseBlankingArbiter() = default;
    ~MouseBlankingArbiter() = default;
    MouseBlankingArbiter(const MouseBlankingArbiter&) = delete;
    MouseBlankingArbiter& operator=(const MouseBlankingArbiter&) = delete;
    MouseBlankingArbiter(MouseBlankingArbiter&&) = delete;
    MouseBlankingArbiter& operator=(MouseBlankingArbiter&&) = delete;

    void Reset() noexcept {
        mouse.Reset();
        lastAppliedMousePacked = 0U;
        fpgaAddr = 0U;
        fpgaData = 0U;
        burstStep = 0U;
        fpgaRw = true;
        hostMousePacked.store(0U, std::memory_order_relaxed);
    }

    void UpdateHostMouse(Byte targetX, Byte targetY, Byte buttons) noexcept {
        const uint32_t clampedX = std::min(targetX, PS2MouseController::MAX_X);
        const uint32_t clampedY = std::min(targetY, PS2MouseController::MAX_Y);
        const uint32_t btns = static_cast<uint32_t>(buttons & 0x07U);
        const uint32_t low24 = (btns << 16U) | (clampedY << 8U) | clampedX;
        const uint32_t cur = hostMousePacked.load(std::memory_order_relaxed);
        if ((cur & 0x00FFFFFFU) == low24 && (cur >> 24U) != 0U) {
            return;
        }
        const uint32_t rawNextSeq = ((cur >> 24U) + 1U) & 0xFFU;
        const uint32_t nextSeq = (rawNextSeq == 0U) ? 1U : rawNextSeq;
        hostMousePacked.store((nextSeq << 24U) | low24, std::memory_order_relaxed);
    }

    [[nodiscard]] inline bool NeedsClock(bool isInBlanking) const noexcept {
        const unsigned always =
            static_cast<unsigned>(!mouse.IsStreamMode()) |
            static_cast<unsigned>(hostMousePacked.load(std::memory_order_relaxed) != lastAppliedMousePacked) |
            static_cast<unsigned>(!fpgaRw);
        const unsigned blankingOnly =
            static_cast<unsigned>(isInBlanking) &
            (static_cast<unsigned>(mouse.IsDirty()) | static_cast<unsigned>(burstStep != 0U));
        return (always | blankingOnly) != 0U;
    }

    [[nodiscard]] bool NeedsClock() const noexcept { return NeedsClock(true); }

    void ClockSlow(bool isInBlanking, std::span<Byte> extraRam, Word btnsOff, Word xOff, Word yOff) noexcept {
        mouse.Clock();

        if (mouse.IsStreamMode()) {
            const uint32_t packed = hostMousePacked.load(std::memory_order_relaxed);
            if (packed != lastAppliedMousePacked) [[unlikely]] {
                lastAppliedMousePacked = packed;
                const auto tx = static_cast<Byte>(packed & 0xFFU);
                const auto ty = static_cast<Byte>((packed >> 8U) & 0xFFU);
                const auto tb = static_cast<Byte>((packed >> 16U) & 0x07U);
                const auto dx = static_cast<int16_t>(static_cast<int16_t>(tx) - static_cast<int16_t>(mouse.GetPosX()));
                const auto dyPs2 = static_cast<int16_t>(static_cast<int16_t>(mouse.GetPosY()) - static_cast<int16_t>(ty));
                if (dx != 0 || dyPs2 != 0 || tb != mouse.GetButtons()) {
                    mouse.InjectPacket(dx, dyPs2, tb);
                }
            }
        }

        if (!isInBlanking) {
            fpgaRw = true;
            return;
        }

        if (mouse.IsDirty() || burstStep > 0U) {
            if (burstStep == 0U) {
                fpgaAddr = btnsOff;
                fpgaData = mouse.GetButtons();
                fpgaRw = false;
                extraRam[btnsOff] = fpgaData;
                burstStep = 1U;
            } else if (burstStep == 1U) {
                fpgaAddr = xOff;
                fpgaData = mouse.GetPosX();
                fpgaRw = false;
                extraRam[xOff] = fpgaData;
                burstStep = 2U;
            } else {
                fpgaAddr = yOff;
                fpgaData = mouse.GetPosY();
                fpgaRw = false;
                extraRam[yOff] = fpgaData;
                burstStep = 0U;
                mouse.ClearDirty();
            }
        } else {
            fpgaRw = true;
        }
    }

    bool SaveState(std::ostream& out) const {
        if (!mouse.SaveState(out)) {
            return false;
        }
        ISerializable::Serialize(out, burstStep);
        ISerializable::Serialize(out, fpgaAddr);
        ISerializable::Serialize(out, fpgaData);
        ISerializable::Serialize(out, fpgaRw);
        return out.good();
    }

    bool LoadState(std::istream& inputStream) {
        if (!mouse.LoadState(inputStream)) {
            return false;
        }
        ISerializable::Deserialize(inputStream, burstStep);
        ISerializable::Deserialize(inputStream, fpgaAddr);
        ISerializable::Deserialize(inputStream, fpgaData);
        ISerializable::Deserialize(inputStream, fpgaRw);
        hostMousePacked.store(0U, std::memory_order_relaxed);
        lastAppliedMousePacked = 0U;
        return inputStream.good();
    }

    [[nodiscard]] const PS2MouseController& GetMouse() const noexcept { return mouse; }
    [[nodiscard]] PS2MouseController& GetMouse() noexcept { return mouse; }
    [[nodiscard]] uint8_t GetBurstStep() const noexcept { return burstStep; }
    [[nodiscard]] Word GetFpgaAddr() const noexcept { return fpgaAddr; }
    [[nodiscard]] Byte GetFpgaData() const noexcept { return fpgaData; }
    [[nodiscard]] bool GetFpgaRw() const noexcept { return fpgaRw; }

   private:
    alignas(64) PS2MouseController mouse{};
    uint32_t lastAppliedMousePacked = 0U;
    Word fpgaAddr = 0U;
    Byte fpgaData = 0U;
    uint8_t burstStep = 0U;
    bool fpgaRw = true;
    alignas(64) std::atomic<uint32_t> hostMousePacked{0U};
};

}  // namespace Hardware
