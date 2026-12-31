#include "Frontend/GUI/Debugger/MemoryMapRasterizer.h"

#include <imgui.h>

#include <algorithm>
#include <cstddef>

#include "Frontend/GUI/Debugger/MemoryDataFormatter.h"
#include "Frontend/GUI/Style/Style.h"

namespace GUI {

namespace {

constexpr uint32_t PackRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) noexcept {
    return static_cast<uint32_t>(r) |
           (static_cast<uint32_t>(g) << 8U) |
           (static_cast<uint32_t>(b) << 16U) |
           (static_cast<uint32_t>(a) << 24U);
}

}  // namespace

void MemoryMapRasterizer::BuildMapPixels(std::span<const Hardware::DeviceRegistration> devices,
                                         std::span<uint32_t, DebugTexture2D::kPixelCount> outPixels) {
    std::fill(outPixels.begin(), outPixels.end(), PackRGBA(0, 0, 0));

    ForEachActiveBusDevice(devices, [&outPixels](const Hardware::DeviceRegistration& reg) {
        const ImVec4 color = Theme::GetDeviceColor(reg.device->GetName());
        const auto red = static_cast<uint8_t>(color.x * 255.0F);
        const auto green = static_cast<uint8_t>(color.y * 255.0F);
        const auto blue = static_cast<uint8_t>(color.z * 255.0F);

        for (int addr = reg.startAddress; addr <= static_cast<int>(reg.endAddress); ++addr) {
            const uint32_t existing = outPixels[static_cast<size_t>(addr)];
            if ((existing & 0x00FFFFFFU) != 0U) {
                const auto prevR = static_cast<uint8_t>(existing & 0xFFU);
                const auto prevG = static_cast<uint8_t>((existing >> 8U) & 0xFFU);
                const auto prevB = static_cast<uint8_t>((existing >> 16U) & 0xFFU);
                outPixels[static_cast<size_t>(addr)] = PackRGBA(
                    static_cast<uint8_t>((prevR + red) / 2U),
                    static_cast<uint8_t>((prevG + green) / 2U),
                    static_cast<uint8_t>((prevB + blue) / 2U));
            } else {
                outPixels[static_cast<size_t>(addr)] = PackRGBA(red, green, blue);
            }
        }
    });
}

}  // namespace GUI
