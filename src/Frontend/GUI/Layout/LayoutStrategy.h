#pragma once

#include <imgui.h>

#include "Frontend/Control/GLRenderTargets.h"

namespace Control {
struct AppState;
class RecordingController;
class SessionController;
class SettingsController;
}  // namespace Control

namespace GUI {

class ConsolePanel;
class ControlPanel;
class DebuggerHost;
class IDEPanel;
class MIDIWorkspacePanel;
class SIDViewerPanel;
class VRAMViewerPanel;

struct WorkspacePanels {
    Control::SessionController& session;
    Control::SettingsController& settings;
    Control::RecordingController& recording;
    DebuggerHost& debuggerHost;
    ControlPanel& controlPanel;
    ConsolePanel& consolePanel;
    SIDViewerPanel& sidPanel;
    VRAMViewerPanel& vramPanel;
    IDEPanel& idePanel;
    MIDIWorkspacePanel& midiPanel;
};

struct WindowSlot {
    ImVec2 pos{};
    ImVec2 size{};
    ImGuiWindowFlags flags = ImGuiWindowFlags_None;
    bool pinBottomContent = false;
    bool showTouchControls = false;
};

struct LayoutMetrics {
    ImVec2 workPos{};
    ImVec2 workSize{};
    float topSectionHeight = 0.0F;
    float uiScale = 1.0F;
};

struct LayoutStyleBasis {
    ImGuiStyle desktopStyle{};
    float desktopFontScale = 1.0F;
    ImGuiStyle compactStyle{};
    float compactFontScale = 1.5F;
};

class ILayoutStrategy {
public:
    ILayoutStrategy() = default;
    virtual ~ILayoutStrategy() = default;
    ILayoutStrategy(const ILayoutStrategy&) = delete;
    ILayoutStrategy& operator=(const ILayoutStrategy&) = delete;
    ILayoutStrategy(ILayoutStrategy&&) = delete;
    ILayoutStrategy& operator=(ILayoutStrategy&&) = delete;

    [[nodiscard]] virtual LayoutMetrics ApplyViewportAndStyle(
        const ImGuiViewport& viewport, const LayoutStyleBasis& basis,
        ImGuiIO& io, ImGuiStyle& style) const = 0;

    virtual void DrawWorkspace(Control::AppState& state,
                               WorkspacePanels& panels,
                               const LayoutMetrics& metrics,
                               ImGuiWindowFlags baseFlags) const = 0;
};

[[nodiscard]] const ILayoutStrategy& ResolveLayoutStrategy(
    Control::LayoutModeOverride overrideMode, ImVec2 viewportSize) noexcept;

}  // namespace GUI
