#pragma once

#include <imgui.h>

#include "Frontend/Control/GLRenderTargets.h"

namespace GUI {

struct WorkspaceContext;
struct WorkspacePanels;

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

    virtual void DrawWorkspace(WorkspaceContext& ctx,
                               WorkspacePanels& panels,
                               const LayoutMetrics& metrics,
                               ImGuiWindowFlags baseFlags) const = 0;
};

[[nodiscard]] const ILayoutStrategy& ResolveLayoutStrategy(
    Control::LayoutModeOverride overrideMode, ImVec2 viewportSize) noexcept;

}  // namespace GUI
