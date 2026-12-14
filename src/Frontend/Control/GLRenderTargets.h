#pragma once

#include "Frontend/GL/GLLoader.h"
#include <array>
#include <cstdint>
#include <utility>

namespace Control {

enum class LayoutModeOverride : std::uint8_t { Auto = 0, ForceDesktop = 1, ForceTabbed = 2 };
enum class CompactTab : std::uint8_t { Console = 0, VRAM = 1, Control = 2, LCD = 3, SID = 4 };

struct GLRenderTargets {
    GLuint vramTexture = 0;
    GLuint sidTexture = 0;
    GLuint sidFBO = 0;
    GLuint lastDisplayTex = 0;

    GLRenderTargets() = default;
    ~GLRenderTargets() {
        Destroy();
    }

    GLRenderTargets(const GLRenderTargets&) = delete;
    GLRenderTargets& operator=(const GLRenderTargets&) = delete;

    GLRenderTargets(GLRenderTargets&& other) noexcept {
        MoveFrom(std::move(other));
    }

    GLRenderTargets& operator=(GLRenderTargets&& other) noexcept {
        if (this != &other) {
            Destroy();
            MoveFrom(std::move(other));
        }
        return *this;
    }

    void Destroy() noexcept {
        if (vramTexture != 0U) {
            glDeleteTextures(1, &vramTexture);
            vramTexture = 0;
        }
        if (sidTexture != 0U) {
            glDeleteTextures(1, &sidTexture);
            sidTexture = 0;
        }
        if (sidFBO != 0U) {
            glDeleteFramebuffers(1, &sidFBO);
            sidFBO = 0;
        }
        lastDisplayTex = 0;
    }

private:
    void MoveFrom(GLRenderTargets&& other) noexcept {
        vramTexture = other.vramTexture;
        sidTexture = other.sidTexture;
        sidFBO = other.sidFBO;
        lastDisplayTex = other.lastDisplayTex;

        other.vramTexture = 0;
        other.sidTexture = 0;
        other.sidFBO = 0;
        other.lastDisplayTex = 0;
    }
};

struct RenderState : public GLRenderTargets {
    int lastDisplayW = 0;
    int lastDisplayH = 0;
    std::array<float, 2> sidWindowPos = {0.0F, 0.0F};
    std::array<float, 2> sidWindowSize = {0.0F, 0.0F};
    float uiScale = 1.0F;
    float crtTime = 0.0F;
    bool vramNeedsRefresh = false;
    bool crtNeedsReset = false;
    LayoutModeOverride layoutOverride = LayoutModeOverride::Auto;
    CompactTab activeMobileTab = CompactTab::Console;
};

}  // namespace Control
