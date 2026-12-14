#pragma once

#include <cstdint>

#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Frontend/GUI/Video/CRTFilter.h"
#include "Hardware/Core/Bus.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct AppState;
}  // namespace Control

namespace GUI {

class VRAMViewerPanel {
public:
    ~VRAMViewerPanel();

    void Draw(Control::AppState& state, const WindowSlot& slot);
    void ForceRefresh(Control::AppState& state);

private:
    void EnsureGPUResources(Control::AppState& state);
    void ReleaseGPUResources(Control::AppState& state);
    void DrawControls(Control::AppState& state);

    CRTFilter crtFilter_;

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
