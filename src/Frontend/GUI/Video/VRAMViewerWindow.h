#pragma once

#include <cstdint>

#include "Frontend/Control/CRTParams.h"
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
    Control::CRTParams lastCrtParams_{};
    bool hasLastCrtParams_ = false;
    int lastCrtW_ = 0;
    int lastCrtH_ = 0;
    int phosphorCooldownFrames_ = 0;
    int targetCrtW_ = 800;
    int targetCrtH_ = 600;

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
