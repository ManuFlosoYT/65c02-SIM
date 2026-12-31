#include "Hardware/Video/GPU.h"

#include <algorithm>
#include <cstring>

namespace Hardware {

void GPU::PublishTripleBufferSnapshot() noexcept {
    if (!frameBuffer) [[unlikely]] {
        frameBuffer = std::make_unique<TripleBuffer<VRAMBuffer>>();
    }
    frameBuffer->Publish(vram);
}

void GPU::PublishFrameIfDirty() noexcept {
    if (vramDirtyLocal) {
        PublishTripleBufferSnapshot();
        vramDirtyLocal = false;
    }
    beamSnapshot.store(rasterTiming.PackBeamSnapshot(), std::memory_order_relaxed);
}

const GPU::VRAMBuffer& GPU::AcquireLatestFrame() const noexcept {
    return frameBuffer ? frameBuffer->AcquireLatest() : vram;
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
    const uint32_t currentVersion = GetVRAMVersion();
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
    vramDirtyLocal = false;
}

void GPU::LoadVRAM(std::span<const uint8_t> data) noexcept {
    for (size_t yIndex = 0; yIndex < VRAM_HEIGHT; ++yIndex) {
        const size_t rowOffset = yIndex * VideoConstants::kVramRowStride;
        if (rowOffset >= data.size()) {
            break;
        }
        const size_t copyCount = std::min<size_t>(VRAM_WIDTH, data.size() - rowOffset);
        std::memcpy(vram[yIndex].data(), data.data() + rowOffset, copyCount);
    }
    PublishTripleBufferSnapshot();
    vramDirtyLocal = false;
}

bool GPU::SaveState(std::ostream& out) const {
    ISerializable::Serialize(out, vram);
    return rasterTiming.SaveState(out);
}

bool GPU::LoadState(std::istream& inputStream) {
    ISerializable::Deserialize(inputStream, vram);
    if (!rasterTiming.LoadState(inputStream)) {
        return false;
    }
    PublishTripleBufferSnapshot();
    beamSnapshot.store(rasterTiming.PackBeamSnapshot(), std::memory_order_relaxed);
    vramDirtyLocal = false;
    return inputStream.good();
}

}  // namespace Hardware
