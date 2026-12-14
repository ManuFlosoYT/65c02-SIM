#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "Frontend/GUI/Video/DebugTexture2D.h"

namespace GUI {

class MemoryHeatmapExporter {
public:
    static void BuildHeatmapPixels(std::span<const uint32_t> readCounts,
                                   std::span<const uint32_t> writeCounts,
                                   std::span<uint32_t, DebugTexture2D::kPixelCount> outPixels);

    [[nodiscard]] static std::string GenerateRawData(std::span<const uint32_t> readCounts,
                                                       std::span<const uint32_t> writeCounts);

    static void ExportRaw(std::span<const uint32_t> readCounts,
                          std::span<const uint32_t> writeCounts);

    static void ExportBmp(std::span<const uint32_t, DebugTexture2D::kPixelCount> pixels);
};

}  // namespace GUI
