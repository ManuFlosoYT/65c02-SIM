#pragma once

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace GUI {

void DrawSDKBrowserPopup(Control::AppState& state, Control::SessionController& session);

}  // namespace GUI
