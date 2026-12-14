#pragma once

namespace Control {
struct AppState;
class SessionController;
class SettingsController;
}  // namespace Control

namespace GUI {

struct DebuggerContext {
    Control::AppState& state;
    Control::SessionController& session;
    Control::SettingsController& settings;
    float uiScale = 1.0F;
};

}  // namespace GUI
