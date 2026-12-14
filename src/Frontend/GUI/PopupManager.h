#pragma once

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace GUI::PopupManager {

void Draw(Control::AppState& state, Control::SessionController& session);

}  // namespace GUI::PopupManager
