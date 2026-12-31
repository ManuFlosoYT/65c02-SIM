#include "Hardware/Video/MicroDosGPU.h"

#include <algorithm>
#include <cstring>

namespace Hardware {

MicroDosGPU::MicroDosGPU() : extraRam(std::make_unique<std::array<Byte, MEMORY_SIZE>>()) {}

void MicroDosGPU::Reset() {
    GPU::Reset();
    extraRam->fill(0);
    mouseArbiter.Reset();
}

void MicroDosGPU::UpdateHostMouse(Byte targetX, Byte targetY, Byte buttons) noexcept {
    mouseArbiter.UpdateHostMouse(targetX, targetY, buttons);
}

void MicroDosGPU::ClockMouseSlowPath() noexcept {
    mouseArbiter.ClockSlow(IsInBlankingInterval(), *extraRam, MOUSE_BTNS_OFFSET, MOUSE_X_OFFSET, MOUSE_Y_OFFSET);
}

void MicroDosGPU::LoadVRAM(std::span<const uint8_t> data) noexcept {
    GPU::LoadVRAM(data);
    const size_t limit = std::min(data.size(), MEMORY_SIZE);
    for (size_t rowStart = VRAM_WIDTH; rowStart < limit; rowStart += VideoConstants::kVramRowStride) {
        const size_t copyCount = std::min<size_t>(VideoConstants::kVramRowStride - VRAM_WIDTH, limit - rowStart);
        std::memcpy(extraRam->data() + rowStart, data.data() + rowStart, copyCount);
    }
}

bool MicroDosGPU::SaveState(std::ostream& out) const {
    if (!GPU::SaveState(out)) {
        return false;
    }
    ISerializable::Serialize(out, *extraRam);
    return mouseArbiter.SaveState(out);
}

bool MicroDosGPU::LoadState(std::istream& inputStream) {
    if (!GPU::LoadState(inputStream)) {
        return false;
    }
    ISerializable::Deserialize(inputStream, *extraRam);
    return mouseArbiter.LoadState(inputStream);
}

}  // namespace Hardware

