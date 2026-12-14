#pragma once

#include <cstdint>

#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct CRTParams;
struct EmulationState;
struct RenderState;
struct ROMState;
}  // namespace Control

namespace GUI {

class VideoRenderSurface;

class VRAMViewerPanel {
public:
    void UpdateVideoFrame(Backend::IEmulatorBackend* backend,
                          const Control::EmulationState& emulation,
                          const Control::CRTParams& crt,
                          Control::RenderState& render,
                          VideoRenderSurface& surface);

    void Draw(Backend::IEmulatorBackend* backend,
              const Control::ROMState& rom,
              const Control::EmulationState& emulation,
              Control::RenderState& render,
              VideoRenderSurface& surface,
              const WindowSlot& slot);

private:
    void DrawControls(Backend::IEmulatorBackend* backend,
                      const Control::ROMState& rom,
                      const Control::EmulationState& emulation,
                      Control::RenderState& render,
                      VideoRenderSurface& surface);
    void ExportVRAMBMP(const VideoRenderSurface& surface);

    Backend::IEmulatorBackend* latestBackend_ = nullptr;
    bool rasterBeamEnabled_ = false;
    bool anyCrtFilters_ = false;

    int selectedPixelX_ = -1;
    int selectedPixelY_ = -1;
    bool hasPixelSelection_ = false;
    const Backend::IEmulatorBackend* lastVramBackend_ = nullptr;
    uint32_t lastVramVersion_ = 0;
    const Backend::IEmulatorBackend* lastMouseBackend_ = nullptr;
    int lastMouseX_ = -1;
    int lastMouseY_ = -1;
    uint8_t lastMouseButtons_ = 0xFFU;
};

}  // namespace GUI
