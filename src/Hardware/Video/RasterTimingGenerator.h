#pragma once

#include <cstdint>

namespace Hardware {

struct RasterTimingGenerator {
    static constexpr uint32_t VRAM_WIDTH = 100;
    static constexpr uint32_t VRAM_HEIGHT = 75;
    static constexpr uint32_t DISPLAY_WIDTH = 132;
    static constexpr uint32_t DISPLAY_HEIGHT = 78;
    static constexpr uint32_t VRAM_HEIGHT_DRAWABLE_BY_CPU = 64;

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
};

}  // namespace Hardware
