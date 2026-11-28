#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <iostream>
#include <span>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Video/RasterTimingGenerator.h"

namespace Hardware {

class GPU : public IBusDevice {
   public:
    static constexpr Byte VRAM_WIDTH = 100;
    static constexpr Byte VRAM_HEIGHT = 75;

    static constexpr Byte DISPLAY_WIDTH = 132;
    static constexpr Byte DISPLAY_HEIGHT = 78;

    // Scanline threshold for GPU blanking interval
    static constexpr Byte VRAM_HEIGHT_DRAWABLE_BY_CPU = 64;

    using VRAMBuffer = std::array<std::array<Byte, VRAM_WIDTH>, VRAM_HEIGHT>;

    struct BeamSnapshot {
        uint32_t pixelX = 0;
        uint32_t pixelY = 0;
        bool isBlanking = false;
    };

    GPU();
    void Reset() override;
    virtual void LoadVRAM(std::span<const uint8_t> data) noexcept;

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inputStream) override;

    virtual inline void Clock() noexcept { rasterTiming.Clock(); }

    [[nodiscard]] inline Word GetPixelX() const noexcept { return static_cast<Word>(rasterTiming.GetPixelX()); }
    [[nodiscard]] inline Word GetPixelY() const noexcept { return static_cast<Word>(rasterTiming.pixelY); }
    [[nodiscard]] inline bool IsInBlankingInterval() const noexcept { return rasterTiming.IsInBlankingInterval(); }
    [[nodiscard]] uint32_t GetDrawingWaitCycles() const noexcept {
        return rasterTiming.GetDrawingWaitCycles();
    }
    void SkipDrawingCycles(uint32_t cycles) noexcept {
        rasterTiming.SkipDrawingCycles(cycles);
    }

    void PublishFrameIfDirty() noexcept;
    [[nodiscard]] const VRAMBuffer& AcquireLatestFrame() const noexcept;
    [[nodiscard]] uint32_t GetVRAMVersion() const noexcept { return vramVersion.load(std::memory_order_acquire); }
    [[nodiscard]] BeamSnapshot GetBeamSnapshot() const noexcept;

    [[nodiscard]] bool ConsumeVRAMDirty() const noexcept;
    void SetVRAMDirty() const noexcept { vramDirtyLocal = true; }
    [[nodiscard]] virtual bool BlocksCPU() const { return true; }

    inline void Write(Word addr, Byte val) override;
    inline void WriteDirect(Word addr, Byte val) override;
    inline Byte Read(Word addr) override;
    inline Byte ReadDirect(Word addr) override;
    [[nodiscard]] inline std::string GetName() const override;

    [[nodiscard]] const VRAMBuffer& GetVRAM() const { return vram; }
    [[nodiscard]] VRAMBuffer& GetVRAM() { return vram; }

    [[nodiscard]] const RasterTimingGenerator& GetRasterTiming() const { return rasterTiming; }
    [[nodiscard]] RasterTimingGenerator& GetRasterTiming() { return rasterTiming; }

   private:
    void PublishTripleBufferSnapshot() noexcept;

    RasterTimingGenerator rasterTiming;
    mutable bool vramDirtyLocal = true;

    alignas(64) mutable std::atomic<uint8_t> readySlot{1};
    std::atomic<uint32_t> vramVersion{1};
    std::atomic<uint32_t> beamSnapshot{0};

    alignas(64) uint8_t backSlot = 2;

    alignas(64) mutable uint8_t frontSlot = 0;
    mutable uint32_t lastAcquiredVersion = 0;
    mutable uint32_t lastConsumedVersion = 0;

    alignas(64) VRAMBuffer vram{};
    alignas(64) mutable std::array<VRAMBuffer, 3> tripleBuffers{};
};

}  // namespace Hardware

namespace Hardware {

inline GPU::GPU() { Reset(); }

inline void GPU::Write(Word addr, Byte val) {
    Byte pixelXAddr = addr & 0x7F;
    Byte pixelYAddr = (addr >> 7) & 0x7F;
    if (pixelXAddr < VRAM_WIDTH && pixelYAddr < VRAM_HEIGHT) [[likely]] {
        vram[pixelYAddr][pixelXAddr] = val;
        vramDirtyLocal = true;
    }
}

inline void GPU::WriteDirect(Word addr, Byte val) {
    Byte pixelXAddr = addr & 0x7F;
    Byte pixelYAddr = (addr >> 7) & 0x7F;
    if (pixelXAddr < VRAM_WIDTH && pixelYAddr < VRAM_HEIGHT) [[likely]] {
        vram[pixelYAddr][pixelXAddr] = val;
        vramDirtyLocal = true;
    }
}

inline Hardware::Byte GPU::Read(Word addr) {
    Byte pixelXAddr = addr & 0x7F;
    Byte pixelYAddr = (addr >> 7) & 0x7F;
    if (pixelXAddr < VRAM_WIDTH && pixelYAddr < VRAM_HEIGHT) [[likely]] {
        return vram[pixelYAddr][pixelXAddr];
    }
    return 0;
}

inline Hardware::Byte GPU::ReadDirect(Word addr) {
    return Read(addr);
}

inline std::string GPU::GetName() const { return "GPU"; }

}  // namespace Hardware
