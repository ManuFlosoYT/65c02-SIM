#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Control {
struct AppState;
class RecordingController;
class SessionController;
class SettingsController;
}  // namespace Control

namespace GUI {

class DebuggerHost;

class ControlPanel {
public:
    void Draw(Control::AppState& state,
              Control::SessionController& session,
              Control::SettingsController& settings,
              Control::RecordingController& recording,
              DebuggerHost& debuggerHost,
              const WindowSlot& slot);

private:
    void DrawButtonBar(Control::AppState& state,
                       Control::SessionController& session,
                       Control::RecordingController& recording);
    void DrawPlaybackControls(Control::AppState& state, Control::RecordingController& recording);
    void DrawRecordingControls(Control::AppState& state, Control::RecordingController& recording);
    void DrawRecordingConfigPopup(Control::AppState& state);
    void DrawTargetIPS(Control::AppState& state);
    void DrawIPSSection(Control::AppState& state);

    int currentUnit_ = 0;
    int lastIPS_ = -1;
    double displayValue_ = 1.0;
};

}  // namespace GUI
