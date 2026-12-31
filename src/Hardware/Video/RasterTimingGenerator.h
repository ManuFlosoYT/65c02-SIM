#pragma once

#include <cstdint>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/ISerializable.h"

namespace Hardware {

struct RasterTimingGenerator {
    static constexpr uint32_t VRAM_WIDTH = VideoConstants::kVramWidth;
    static constexpr uint32_t DISPLAY_WIDTH = VideoConstants::kDisplayWidth;
    static constexpr uint32_t DISPLAY_HEIGHT = VideoConstants::kDisplayHeight;
    static constexpr uint32_t VRAM_HEIGHT_DRAWABLE_BY_CPU = VideoConstants::kVramHeightDrawableByCpu;

    uint8_t ticksToNextEvent = static_cast<uint8_t>(VRAM_WIDTH);
    bool isBlanking = false;
    uint8_t pixelY = 0;
    bool isYDrawing = true;

    constexpr void Reset() noexcept {
        ticksToNextEvent = static_cast<uint8_t>(VRAM_WIDTH);
        isBlanking = false;
        pixelY = 0;
        isYDrawing = true;
    }

    constexpr void Clock() noexcept {
        if (--ticksToNextEvent == 0) [[unlikely]] {
            if (!isBlanking) {
                isBlanking = true;
                ticksToNextEvent = static_cast<uint8_t>(DISPLAY_WIDTH - VRAM_WIDTH);
            } else {
                if (++pixelY == VRAM_HEIGHT_DRAWABLE_BY_CPU) {
                    isYDrawing = false;
                } else if (pixelY == DISPLAY_HEIGHT) {
                    pixelY = 0;
                    isYDrawing = true;
                }

                if (isYDrawing) {
                    isBlanking = false;
                    ticksToNextEvent = static_cast<uint8_t>(VRAM_WIDTH);
                } else {
                    isBlanking = true;
                    ticksToNextEvent = static_cast<uint8_t>(DISPLAY_WIDTH);
                }
            }
        }
    }

    [[nodiscard]] constexpr uint32_t GetPixelX() const noexcept {
        return (isBlanking ? DISPLAY_WIDTH : VRAM_WIDTH) - ticksToNextEvent;
    }

    [[nodiscard]] constexpr bool IsInBlankingInterval() const noexcept { return isBlanking; }

    [[nodiscard]] constexpr uint32_t GetDrawingWaitCycles() const noexcept {
        return (!isBlanking && ticksToNextEvent > 1) ? (ticksToNextEvent - 1) : 0;
    }

    constexpr void SkipDrawingCycles(uint32_t cycles) noexcept {
        ticksToNextEvent = static_cast<uint8_t>(ticksToNextEvent - cycles);
    }

    [[nodiscard]] constexpr uint32_t PackBeamSnapshot() const noexcept {
        return (static_cast<uint32_t>(IsInBlankingInterval() ? 1U : 0U) << 16U) |
               ((static_cast<uint32_t>(pixelY) & 0xFFU) << 8U) |
               (GetPixelX() & 0xFFU);
    }

    bool SaveState(std::ostream& out) const {
        const uint32_t pixelX = GetPixelX();
        const uint32_t pixelYVal = pixelY;
        const uint32_t ticks = ticksToNextEvent;
        ISerializable::Serialize(out, pixelX);
        ISerializable::Serialize(out, pixelYVal);
        ISerializable::Serialize(out, isBlanking);
        ISerializable::Serialize(out, isYDrawing);
        ISerializable::Serialize(out, ticks);
        return out.good();
    }

    bool LoadState(std::istream& inputStream) {
        uint32_t pixelX = 0;
        uint32_t pixelYVal = 0;
        uint32_t ticks = 0;
        ISerializable::Deserialize(inputStream, pixelX);
        ISerializable::Deserialize(inputStream, pixelYVal);
        ISerializable::Deserialize(inputStream, isBlanking);
        ISerializable::Deserialize(inputStream, isYDrawing);
        ISerializable::Deserialize(inputStream, ticks);
        pixelY = static_cast<uint8_t>(pixelYVal);
        ticksToNextEvent = static_cast<uint8_t>(ticks);
        return inputStream.good();
    }
};

}  // namespace Hardware
