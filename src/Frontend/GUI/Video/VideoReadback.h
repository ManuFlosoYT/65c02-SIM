#pragma once

#include <cstdint>
#include <vector>

namespace GUI {

class VideoRenderSurface;

class VideoReadback {
public:
    [[nodiscard]] static bool TryReadProcessedRGB(const VideoRenderSurface& surface,
                                                  std::vector<uint8_t>& outRgb,
                                                  int& outWidth,
                                                  int& outHeight);
};

}  // namespace GUI
