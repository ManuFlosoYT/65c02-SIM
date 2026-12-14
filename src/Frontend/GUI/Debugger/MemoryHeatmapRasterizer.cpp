#include "Frontend/GUI/Debugger/MemoryHeatmapRasterizer.h"

#include <algorithm>
#include <cmath>

namespace GUI {

void MemoryHeatmapRasterizer::BuildHeatmapPixels(std::span<const uint32_t> readCounts,
                                                   std::span<const uint32_t> writeCounts,
                                                   std::span<uint32_t, DebugTexture2D::kPixelCount> outPixels) {
    const size_t count = std::min({readCounts.size(), writeCounts.size(), outPixels.size()});
    uint32_t maxAccess = 0;
    for (size_t i = 0; i < count; ++i) {
        maxAccess = std::max({maxAccess, readCounts[i], writeCounts[i]});
    }

    if (maxAccess == 0) {
        std::fill(outPixels.begin(), outPixels.end(), 0xFF000000U);
        return;
    }

    const float invLogMax255 = 255.0F / std::log(static_cast<float>(maxAccess) + 1.0F);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t w = writeCounts[i];
        const uint32_t r = readCounts[i];
        const uint8_t red = (w > 0) ? static_cast<uint8_t>(std::log(static_cast<float>(w) + 1.0F) * invLogMax255) : 0;
        const uint8_t blue = (r > 0) ? static_cast<uint8_t>(std::log(static_cast<float>(r) + 1.0F) * invLogMax255) : 0;
        outPixels[i] = static_cast<uint32_t>(red) | (static_cast<uint32_t>(blue) << 16U) | 0xFF000000U;
    }
}

}  // namespace GUI
