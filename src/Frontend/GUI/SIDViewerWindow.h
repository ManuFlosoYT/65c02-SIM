#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Frontend/GUI/SIDAudioAnalyzer.h"
#include "Frontend/GUI/SIDFilterTrackerTab.h"
#include "Frontend/GUI/SIDOscilloscopeTab.h"
#include "Frontend/GUI/SIDSpectrumTab.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct EmulationState;
struct RenderState;
}  // namespace Control

namespace GUI {

class SIDViewerPanel {
public:
    void Draw(Backend::IEmulatorBackend* backend,
              const Control::EmulationState& emulation,
              Control::RenderState& render,
              bool midiAudioActive,
              const WindowSlot& slot);

private:
    void DrawContent(Backend::IEmulatorBackend* backend,
                     const Control::EmulationState& emulation,
                     bool shouldUpdate,
                     float uiScale);

    SIDAudioAnalyzer audioAnalyzer_;
    SIDOscilloscopeTab oscTab_;
    SIDSpectrumTab spectrumTab_;
    SIDFilterTrackerTab filterTrackerTab_;
    double sidTime_ = 0.0;
};

}  // namespace GUI
