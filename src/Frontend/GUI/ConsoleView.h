#pragma once

#include <string>

#include "Hardware/Core/Console.h"

namespace Control {
struct AppState;
}  // namespace Control

namespace GUI {

struct ConsoleViewState {
    ::Console::RenderSnapshot snapshot;
    float lastScrollY = -1.0F;
    bool autoScroll = true;
    std::string copyBuffer;
};

void PasteClipboardToBackend(Control::AppState& state);
void HandleConsoleInput(Control::AppState& state);
void DrawConsoleView(Control::AppState& state, ConsoleViewState& viewState);

}  // namespace GUI
