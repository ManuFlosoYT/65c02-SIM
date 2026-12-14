#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct EmulationState;
struct RenderState;
struct ROMState;
struct ScriptState;
class RecordingController;
class RomCartridgeController;
}  // namespace Control

namespace GUI {

class ControlPanel {
public:
    void Draw(Backend::IEmulatorBackend* backend,
              Control::ROMState& rom,
              Control::EmulationState& emulation,
              const Control::ScriptState& script,
              Control::RomCartridgeController& romCartridge,
              Control::RecordingController& recording,
              const Control::RenderState& render,
              const WindowSlot& slot);

    [[nodiscard]] bool ConsumeOpenSettingsRequest() noexcept;

private:
    void DrawButtonBar(Backend::IEmulatorBackend* backend,
                       const Control::ROMState& rom,
                       Control::EmulationState& emulation,
                       const Control::ScriptState& script,
                       Control::RomCartridgeController& romCartridge,
                       Control::RecordingController& recording,
                       float uiScale);
    void DrawPlaybackControls(Backend::IEmulatorBackend* backend,
                              const Control::ROMState& rom,
                              Control::EmulationState& emulation,
                              const Control::ScriptState& script,
                              Control::RecordingController& recording);
    void DrawRecordingControls(Backend::IEmulatorBackend* backend,
                               const Control::ROMState& rom,
                               Control::EmulationState& emulation,
                               Control::RecordingController& recording);
    void DrawRecordingConfigPopup(Control::EmulationState& emulation, Control::RecordingController& recording);
    void DrawTargetIPS(Backend::IEmulatorBackend* backend, Control::EmulationState& emulation, float uiScale);
    void DrawIPSSection(Backend::IEmulatorBackend* backend, Control::EmulationState& emulation, float uiScale);

    Backend::IEmulatorBackend* latestBackend_ = nullptr;
    bool openSettingsRequested_ = false;
    int currentUnit_ = 0;
    int lastIPS_ = -1;
    double displayValue_ = 1.0;
};

}  // namespace GUI
