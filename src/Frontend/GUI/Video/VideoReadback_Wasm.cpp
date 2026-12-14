#include "Frontend/GUI/Video/VideoReadback.h"

namespace GUI {

bool VideoReadback::TryReadProcessedRGB(const VideoRenderSurface& /*surface*/,
                                        std::vector<uint8_t>& /*outRgb*/,
                                        int& /*outWidth*/,
                                        int& /*outHeight*/) {
    return false;
}

}  // namespace GUI
