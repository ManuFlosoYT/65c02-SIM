#pragma once

#include <cstdint>
#include <imgui.h>
#include <optional>
#include <span>

#include "Frontend/GL/GLLoader.h"

namespace GUI {

class DebugTexture2D {
public:
    static constexpr int kSize = 256;
    static constexpr std::size_t kPixelCount = static_cast<std::size_t>(kSize) * kSize;

    DebugTexture2D() = default;
    ~DebugTexture2D();

    DebugTexture2D(const DebugTexture2D&) = delete;
    DebugTexture2D& operator=(const DebugTexture2D&) = delete;
    DebugTexture2D(DebugTexture2D&& other) noexcept;
    DebugTexture2D& operator=(DebugTexture2D&& other) noexcept;

    void Upload(std::span<const uint32_t, kPixelCount> pixels);
    void Destroy() noexcept;

    [[nodiscard]] GLuint TextureId() const noexcept { return textureId_; }
    [[nodiscard]] ImTextureID ImGuiTextureId() const noexcept {
        return static_cast<ImTextureID>(textureId_);
    }

private:
    GLuint textureId_ = 0;
};

[[nodiscard]] std::optional<uint16_t> ScreenPosToMemoryAddress(
    ImVec2 mousePos, ImVec2 imgMin, ImVec2 imgSize) noexcept;

}  // namespace GUI
