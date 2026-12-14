#pragma once

#include <cstdint>
#include <span>

#include "Frontend/GUI/Video/DebugTexture2D.h"

namespace GUI {

class MemoryHeatmapRasterizer {
public:
    static void BuildHeatmapPixels(std::span<const uint32_t> readCounts,
                                   std::span<const uint32_t> writeCounts,
                                   std::span<uint32_t, DebugTexture2D::kPixelCount> outPixels);
};

}  // namespace GUI
