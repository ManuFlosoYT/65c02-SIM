#pragma once

#include <cstdint>
#include <span>

#include "Frontend/GUI/Video/DebugTexture2D.h"
#include "Hardware/Core/Bus.h"

namespace GUI {

class MemoryMapRasterizer {
public:
    static void BuildMapPixels(std::span<const Hardware::DeviceRegistration> devices,
                               std::span<uint32_t, DebugTexture2D::kPixelCount> outPixels);
};

}  // namespace GUI
