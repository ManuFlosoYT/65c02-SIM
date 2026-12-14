#pragma once

#include <functional>

#include "Frontend/GUI/ConsoleView.h"
#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct RenderState;
struct ROMState;
struct SDKState;
class RomCartridgeController;
}  // namespace Control

namespace GUI {

class ConsolePanel {
public:
    void Draw(Backend::IEmulatorBackend* backend,
              const Control::ROMState& rom,
              Control::SDKState& sdk,
              const Control::RenderState& render,
              Control::RomCartridgeController& romCartridge,
              const std::function<void()>& onOpenIDE,
              const WindowSlot& slot);

private:
    void DrawButtonBar(Backend::IEmulatorBackend* backend,
                       const Control::ROMState& rom,
                       Control::SDKState& sdk,
                       const Control::RenderState& render,
                       Control::RomCartridgeController& romCartridge,
                       const std::function<void()>& onOpenIDE,
                       bool forceTouchControls);
    void DrawCopyOutputModal(float uiScale);

    ConsoleViewState viewState_;
};

}  // namespace GUI
