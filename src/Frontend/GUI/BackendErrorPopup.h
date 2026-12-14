#pragma once

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace GUI {

void DrawBackendErrorPopup(Control::AppState& state, Control::SessionController& session);

}  // namespace GUI

namespace Frontend {
using GUI::DrawBackendErrorPopup;
}  // namespace Frontend
