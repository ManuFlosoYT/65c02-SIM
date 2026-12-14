#pragma once

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct ScriptState;
}  // namespace Control

namespace GUI {

void DrawScriptConsoleWindow(Backend::IEmulatorBackend* backend, Control::ScriptState& script, float uiScale = 1.0F);

}  // namespace GUI
