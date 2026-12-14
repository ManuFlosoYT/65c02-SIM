#include "Frontend/GUI/Video/VideoReadback.h"

#include "Frontend/GL/GLLoader.h"
#include "Frontend/GUI/Video/VideoRenderSurface.h"

namespace GUI {

bool VideoReadback::TryReadProcessedRGB(const VideoRenderSurface& surface,
                                        std::vector<uint8_t>& outRgb,
                                        int& outWidth,
                                        int& outHeight) {
    if (!surface.HasProcessedDisplay()) {
        return false;
    }

    outWidth = surface.LastDisplayW();
    outHeight = surface.LastDisplayH();
    outRgb.resize(static_cast<size_t>(outWidth) * static_cast<size_t>(outHeight) * 3U);

    glBindTexture(GL_TEXTURE_2D, surface.LastDisplayTex());
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, outRgb.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

}  // namespace GUI
