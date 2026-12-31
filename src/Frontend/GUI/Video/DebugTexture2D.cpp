#include "Frontend/GUI/Video/DebugTexture2D.h"

#include <algorithm>
#include <utility>

namespace GUI {

DebugTexture2D::~DebugTexture2D() {
    Destroy();
}

DebugTexture2D::DebugTexture2D(DebugTexture2D&& other) noexcept
    : textureId_(std::exchange(other.textureId_, 0)) {}

DebugTexture2D& DebugTexture2D::operator=(DebugTexture2D&& other) noexcept {
    if (this != &other) {
        Destroy();
        textureId_ = std::exchange(other.textureId_, 0);
    }
    return *this;
}

void DebugTexture2D::Upload(std::span<const uint32_t, kPixelCount> pixels) {
    if (textureId_ == 0U) {
        glGenTextures(1, &textureId_);
        glBindTexture(GL_TEXTURE_2D, textureId_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    } else {
        glBindTexture(GL_TEXTURE_2D, textureId_);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kSize, kSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void DebugTexture2D::Destroy() noexcept {
    if (textureId_ != 0U) {
        glDeleteTextures(1, &textureId_);
        textureId_ = 0;
    }
}

std::optional<uint16_t> ScreenPosToMemoryAddress(ImVec2 mousePos, ImVec2 imgMin, ImVec2 imgSize) noexcept {
    if (imgSize.x <= 0.0F || imgSize.y <= 0.0F) {
        return std::nullopt;
    }
    const float relX = (mousePos.x - imgMin.x) / imgSize.x;
    const float relY = (mousePos.y - imgMin.y) / imgSize.y;
    if (relX < 0.0F || relX >= 1.0F || relY < 0.0F || relY >= 1.0F) {
        return std::nullopt;
    }
    const int px = std::clamp(static_cast<int>(relX * static_cast<float>(DebugTexture2D::kSize)),
                              0, DebugTexture2D::kSize - 1);
    const int py = std::clamp(static_cast<int>(relY * static_cast<float>(DebugTexture2D::kSize)),
                              0, DebugTexture2D::kSize - 1);
    return static_cast<uint16_t>((py << 8) | px);
}

}  // namespace GUI
