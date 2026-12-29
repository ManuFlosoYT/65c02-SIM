#pragma once

namespace Control {
struct UpdateState;
}  // namespace Control

namespace GUI {

void DrawUpdatePopup(Control::UpdateState& update, bool& requestExit);

}  // namespace GUI
