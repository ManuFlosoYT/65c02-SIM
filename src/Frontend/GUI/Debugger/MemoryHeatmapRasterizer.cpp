#include "Frontend/GUI/Debugger/MemoryHeatmapRasterizer.h"

#include <algorithm>
#include <bit>
#include <cstdint>

namespace GUI {

namespace {

[[nodiscard]] float FastLog2Positive(float x) noexcept {
    // IEEE-754 exponent + quadratic mantissa fit; exact at powers of two, monotonic for x > 0.
    const uint32_t bits = std::bit_cast<uint32_t>(x);
    const float expPart = static_cast<float>(static_cast<int32_t>((bits >> 23U) & 0xFFU) - 127);
    const float mantissa = std::bit_cast<float>((bits & 0x007FFFFFU) | 0x3F800000U) - 1.0F;
    return expPart + mantissa * (1.33F - 0.33F * mantissa);
}

}  // namespace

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

    const float invLog2Max255 = 255.0F / FastLog2Positive(static_cast<float>(maxAccess) + 1.0F);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t w = writeCounts[i];
        const uint32_t r = readCounts[i];
        const uint8_t red =
            (w > 0) ? static_cast<uint8_t>(std::min(255.0F, FastLog2Positive(static_cast<float>(w) + 1.0F) * invLog2Max255))
                    : 0;
        const uint8_t blue =
            (r > 0) ? static_cast<uint8_t>(std::min(255.0F, FastLog2Positive(static_cast<float>(r) + 1.0F) * invLog2Max255))
                    : 0;
        outPixels[i] = static_cast<uint32_t>(red) | (static_cast<uint32_t>(blue) << 16U) | 0xFF000000U;
    }
}

}  // namespace GUI
