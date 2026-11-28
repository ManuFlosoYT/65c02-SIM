#include "Hardware/Video/GPU.h"

#include <algorithm>
#include <cstring>

namespace Hardware {

void GPU::PublishTripleBufferSnapshot() noexcept {
    std::memcpy(tripleBuffers[backSlot].data(), vram.data(), sizeof(VRAMBuffer));
    backSlot = readySlot.exchange(backSlot, std::memory_order_acq_rel);
    vramVersion.fetch_add(1U, std::memory_order_release);
}

void GPU::PublishFrameIfDirty() noexcept {
    if (vramDirtyLocal) {
        PublishTripleBufferSnapshot();
        vramDirtyLocal = false;
    }
    const uint32_t packed = (static_cast<uint32_t>(rasterTiming.IsInBlankingInterval() ? 1U : 0U) << 16U) |
                            ((static_cast<uint32_t>(rasterTiming.pixelY) & 0xFFU) << 8U) |
                            (rasterTiming.GetPixelX() & 0xFFU);
    beamSnapshot.store(packed, std::memory_order_relaxed);
}

const GPU::VRAMBuffer& GPU::AcquireLatestFrame() const noexcept {
    const uint32_t currentVersion = vramVersion.load(std::memory_order_acquire);
    if (currentVersion != lastAcquiredVersion) {
        frontSlot = readySlot.exchange(frontSlot, std::memory_order_acq_rel);
        lastAcquiredVersion = currentVersion;
    }
    return tripleBuffers[frontSlot];
}

GPU::BeamSnapshot GPU::GetBeamSnapshot() const noexcept {
    const uint32_t packed = beamSnapshot.load(std::memory_order_relaxed);
    return BeamSnapshot{
        .pixelX = packed & 0xFFU,
        .pixelY = (packed >> 8U) & 0xFFU,
        .isBlanking = ((packed >> 16U) & 0x01U) != 0U,
    };
}

bool GPU::ConsumeVRAMDirty() const noexcept {
    const uint32_t currentVersion = vramVersion.load(std::memory_order_acquire);
    const bool dirty = vramDirtyLocal || (currentVersion != lastConsumedVersion);
    vramDirtyLocal = false;
    lastConsumedVersion = currentVersion;
    return dirty;
}

void GPU::Reset() {
    rasterTiming.Reset();
    for (auto& row : vram) {
        row.fill(0);
    }
    PublishTripleBufferSnapshot();
    beamSnapshot.store(0U, std::memory_order_relaxed);
    vramDirtyLocal = true;
}

void GPU::LoadVRAM(std::span<const uint8_t> data) noexcept {
    for (size_t yIndex = 0; yIndex < VRAM_HEIGHT; ++yIndex) {
        const size_t rowOffset = yIndex * 128U;
        if (rowOffset >= data.size()) {
            break;
        }
        const size_t copyCount = std::min<size_t>(VRAM_WIDTH, data.size() - rowOffset);
        std::memcpy(vram[yIndex].data(), data.data() + rowOffset, copyCount);
    }
    PublishTripleBufferSnapshot();
    vramDirtyLocal = true;
}

bool GPU::SaveState(std::ostream& out) const {
    ISerializable::Serialize(out, vram);
    const uint32_t pixelX = rasterTiming.GetPixelX();
    const uint32_t pixelY = rasterTiming.pixelY;
    const uint32_t ticks = rasterTiming.ticksToNextEvent;
    ISerializable::Serialize(out, pixelX);
    ISerializable::Serialize(out, pixelY);
    ISerializable::Serialize(out, rasterTiming.isBlanking);
    ISerializable::Serialize(out, rasterTiming.isYDrawing);
    ISerializable::Serialize(out, ticks);
    return out.good();
}

bool GPU::LoadState(std::istream& inputStream) {
    ISerializable::Deserialize(inputStream, vram);
    uint32_t pixelX = 0;
    uint32_t pixelY = 0;
    uint32_t ticks = 0;
    ISerializable::Deserialize(inputStream, pixelX);
    ISerializable::Deserialize(inputStream, pixelY);
    ISerializable::Deserialize(inputStream, rasterTiming.isBlanking);
    ISerializable::Deserialize(inputStream, rasterTiming.isYDrawing);
    ISerializable::Deserialize(inputStream, ticks);
    rasterTiming.pixelY = static_cast<uint8_t>(pixelY);
    rasterTiming.ticksToNextEvent = static_cast<uint8_t>(ticks);
    PublishTripleBufferSnapshot();
    const uint32_t packed = (static_cast<uint32_t>(rasterTiming.IsInBlankingInterval() ? 1U : 0U) << 16U) |
                            ((static_cast<uint32_t>(rasterTiming.pixelY) & 0xFFU) << 8U) |
                            (rasterTiming.GetPixelX() & 0xFFU);
    beamSnapshot.store(packed, std::memory_order_relaxed);
    vramDirtyLocal = true;
    return inputStream.good();
}

}  // namespace Hardware
