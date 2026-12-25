#pragma once

#include <cstdint>
#include <span>

#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/RecordingController.h"
#include "Frontend/GL/GLLoader.h"
#include "Frontend/GUI/Video/CRTFilter.h"

namespace GUI {

class VideoRenderSurface {
public:
    VideoRenderSurface() = default;
    ~VideoRenderSurface();

    VideoRenderSurface(const VideoRenderSurface&) = delete;
    VideoRenderSurface& operator=(const VideoRenderSurface&) = delete;
    VideoRenderSurface(VideoRenderSurface&&) = delete;
    VideoRenderSurface& operator=(VideoRenderSurface&&) = delete;

    void EnsureVRAMTexture(int width, int height);
    void UploadVRAMRGB(int width, int height, std::span<const uint8_t> rgbPixels);
    void ReleaseCRT() noexcept;
    void ReleaseVRAMAndCRT() noexcept;

    GLuint ApplyCRT(int width, int height, const Control::CRTParams& params, float time);
    void ResetCRT();
    void SetDisplayAsRawVRAM(int width, int height) noexcept;

    void EnsureSIDCaptureTarget(int width, int height);
    void ReleaseSIDCaptureTarget() noexcept;
    void Destroy() noexcept;

    [[nodiscard]] GLuint VramTexture() const noexcept { return vramTexture_; }
    [[nodiscard]] GLuint SidTexture() const noexcept { return sidTexture_; }
    [[nodiscard]] GLuint SidFBO() const noexcept { return sidFBO_; }
    [[nodiscard]] GLuint LastDisplayTex() const noexcept { return lastDisplayTex_; }
    [[nodiscard]] int LastDisplayW() const noexcept { return lastDisplayW_; }
    [[nodiscard]] int LastDisplayH() const noexcept { return lastDisplayH_; }
    [[nodiscard]] bool HasProcessedDisplay() const noexcept {
        return lastDisplayTex_ != 0U && lastDisplayTex_ != vramTexture_ && lastDisplayW_ > 0 && lastDisplayH_ > 0;
    }

    [[nodiscard]] Control::VideoFrameSource GetFrameSource() const noexcept;

private:
    GLuint vramTexture_ = 0;
    GLuint sidTexture_ = 0;
    GLuint sidFBO_ = 0;
    GLuint lastDisplayTex_ = 0;
    int lastDisplayW_ = 0;
    int lastDisplayH_ = 0;
    CRTFilter crtFilter_;
};

}  // namespace GUI
