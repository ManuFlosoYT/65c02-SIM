#include "Frontend/GUI/Video/VideoRenderSurface.h"

#include <vector>

namespace GUI {

VideoRenderSurface::~VideoRenderSurface() {
    Destroy();
}

void VideoRenderSurface::EnsureVRAMTexture(int width, int height) {
    if (vramTexture_ == 0U) {
        glGenTextures(1, &vramTexture_);
        glBindTexture(GL_TEXTURE_2D, vramTexture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        const std::vector<uint8_t> emptyPixels(static_cast<std::size_t>(width) * height * 3U, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, emptyPixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void VideoRenderSurface::UploadVRAMRGB(int width, int height, std::span<const uint8_t> rgbPixels) {
    EnsureVRAMTexture(width, height);
    glBindTexture(GL_TEXTURE_2D, vramTexture_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, rgbPixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void VideoRenderSurface::ReleaseCRT() noexcept {
    if (crtFilter_.IsInitialized()) {
        crtFilter_.Destroy();
    }
    if (lastDisplayTex_ != vramTexture_) {
        lastDisplayTex_ = 0;
        lastDisplayW_ = 0;
        lastDisplayH_ = 0;
    }
}

void VideoRenderSurface::ReleaseVRAMAndCRT() noexcept {
    if (vramTexture_ != 0U) {
        glDeleteTextures(1, &vramTexture_);
        vramTexture_ = 0;
    }
    ReleaseCRT();
    lastDisplayTex_ = 0;
    lastDisplayW_ = 0;
    lastDisplayH_ = 0;
}

GLuint VideoRenderSurface::ApplyCRT(int width, int height, const Control::CRTParams& params, float time) {
    if (!crtFilter_.IsInitialized()) {
        crtFilter_.Init(width, height);
    }
    lastDisplayTex_ = crtFilter_.Apply(vramTexture_, width, height, params, time);
    lastDisplayW_ = width;
    lastDisplayH_ = height;
    return lastDisplayTex_;
}

void VideoRenderSurface::ResetCRT() {
    if (crtFilter_.IsInitialized()) {
        crtFilter_.Reset();
    }
    lastDisplayTex_ = 0;
}

void VideoRenderSurface::SetDisplayAsRawVRAM(int width, int height) noexcept {
    lastDisplayTex_ = vramTexture_;
    lastDisplayW_ = width;
    lastDisplayH_ = height;
}

void VideoRenderSurface::EnsureSIDCaptureTarget(int width, int height) {
    if (sidFBO_ != 0U) {
        return;
    }
    GLint prevFBO = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

    glGenTextures(1, &sidTexture_);
    glBindTexture(GL_TEXTURE_2D, sidTexture_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);

    glGenFramebuffers(1, &sidFBO_);
    glBindFramebuffer(GL_FRAMEBUFFER, sidFBO_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sidTexture_, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFBO));
}

void VideoRenderSurface::ReleaseSIDCaptureTarget() noexcept {
    if (sidTexture_ != 0U) {
        glDeleteTextures(1, &sidTexture_);
        sidTexture_ = 0;
    }
    if (sidFBO_ != 0U) {
        glDeleteFramebuffers(1, &sidFBO_);
        sidFBO_ = 0;
    }
}

void VideoRenderSurface::Destroy() noexcept {
    ReleaseVRAMAndCRT();
    ReleaseSIDCaptureTarget();
}

Control::VideoFrameSource VideoRenderSurface::GetFrameSource() const noexcept {
    return Control::VideoFrameSource{
        .rawTextureId = vramTexture_,
        .processedTextureId = lastDisplayTex_ != 0U ? lastDisplayTex_ : vramTexture_,
        .processedWidth = lastDisplayW_,
        .processedHeight = lastDisplayH_,
        .sidTextureId = sidTexture_,
    };
}

}  // namespace GUI
