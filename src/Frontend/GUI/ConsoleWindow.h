#pragma once

#include <functional>

#include "Frontend/GUI/ConsoleView.h"
#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace GUI {

class ConsolePanel {
public:
    void Draw(Control::AppState& state,
              Control::SessionController& session,
              const std::function<void()>& onOpenIDE,
              const WindowSlot& slot);

private:
    void DrawButtonBar(Control::AppState& state,
                       Control::SessionController& session,
                       const std::function<void()>& onOpenIDE,
                       bool forceTouchControls);
    void DrawCopyOutputModal(const Control::AppState& state);

    ConsoleViewState viewState_;
};

}  // namespace GUI
