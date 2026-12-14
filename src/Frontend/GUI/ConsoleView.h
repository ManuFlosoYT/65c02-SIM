#pragma once

#include <string>

#include "Hardware/Core/Console.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace GUI {

struct ConsoleViewState {
    ::Console::RenderSnapshot snapshot;
    float lastScrollY = -1.0F;
    bool autoScroll = true;
    std::string copyBuffer;
};

void PasteClipboardToBackend(Backend::IEmulatorBackend* backend);
void HandleConsoleInput(Backend::IEmulatorBackend* backend);
void DrawConsoleView(Backend::IEmulatorBackend* backend, float uiScale, ConsoleViewState& viewState);

}  // namespace GUI
