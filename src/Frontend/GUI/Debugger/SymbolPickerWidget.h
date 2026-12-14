#pragma once

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct ROMState;
}  // namespace Control

namespace GUI {

class SymbolPickerWidget {
public:
    static void DrawLoadButton(const char* dialogKey,
                               Control::ROMState& rom,
                               Backend::IEmulatorBackend* backend);
};

}  // namespace GUI
