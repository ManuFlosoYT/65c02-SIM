#include "Frontend/GUI/Layout/LayoutStrategy.h"

#include <SDL3/SDL.h>

#include <algorithm>

#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/ConsoleWindow.h"
#include "Frontend/GUI/ControlWindow.h"
#include "Frontend/GUI/IDEWindow.h"
#include "Frontend/GUI/LCDWindow.h"
#include "Frontend/GUI/SIDViewerWindow.h"
#include "Frontend/GUI/ScriptConsoleWindow.h"
#include "Frontend/GUI/Video/VRAMViewerWindow.h"

namespace GUI {

namespace {

class DesktopLayout final : public ILayoutStrategy {
public:
    [[nodiscard]] LayoutMetrics ApplyViewportAndStyle(
        const ImGuiViewport& viewport, const LayoutStyleBasis& basis,
        ImGuiIO& io, ImGuiStyle& style) const override {
        ImVec2 workPos = viewport.WorkPos;
        ImVec2 workSize = viewport.WorkSize;
        float topSectionHeight = workSize.y * 0.36F;
        float uiScale = 1.0F;

        if (workSize.y > 0.0F && workSize.x > 0.0F) {
            constexpr float targetAspect = 16.0F / 9.0F;
            const float idealHeight = workSize.x / targetAspect;
            const float missingHeight = idealHeight - workSize.y;
            if (missingHeight > 0.0F && missingHeight <= idealHeight * 0.15F) {
                topSectionHeight = idealHeight * 0.36F;
            } else {
                const float currentAspect = workSize.x / workSize.y;
                if (currentAspect > targetAspect) {
                    const float targetWidth = workSize.y * targetAspect;
                    workPos.x += (workSize.x - targetWidth) * 0.5F;
                    workSize.x = targetWidth;
                } else if (currentAspect < targetAspect) {
                    const float targetHeight = workSize.x / targetAspect;
                    workPos.y += (workSize.y - targetHeight) * 0.5F;
                    workSize.y = targetHeight;
                }
                topSectionHeight = workSize.y * 0.36F;
            }

            uiScale = std::max(0.25F, workSize.x / 1920.0F);
            io.FontGlobalScale = basis.desktopFontScale * uiScale;
            style = basis.desktopStyle;
            style.ScaleAllSizes(uiScale);
        }

        return {workPos, workSize, topSectionHeight, uiScale};
    }

    void DrawWorkspace(Control::AppState& state, const LayoutMetrics& metrics,
                       ImGuiWindowFlags baseFlags) const override {
        const float mainColWidth = metrics.workSize.x * 0.47F;
        const float lcdHeight = metrics.workSize.y * 0.144F;
        const float controlHeight = metrics.topSectionHeight - lcdHeight;
        const float sidWidth = metrics.workSize.x - mainColWidth;
        const float leftHalfWidth = metrics.workSize.x * 0.5F;
        const float bottomHeight = metrics.workSize.y - metrics.topSectionHeight;

        DrawControlWindow(
            state,
            {metrics.workPos, ImVec2(mainColWidth, controlHeight),
             baseFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse,
             true, false});
        DrawLCDWindow(
            state,
            {ImVec2(metrics.workPos.x, metrics.workPos.y + controlHeight),
             ImVec2(mainColWidth, lcdHeight), baseFlags, false, false});
        DrawSIDViewerWindow(
            state,
            {ImVec2(metrics.workPos.x + mainColWidth, metrics.workPos.y),
             ImVec2(sidWidth, metrics.topSectionHeight), baseFlags, false, false});
        DrawConsoleWindow(
            state,
            {ImVec2(metrics.workPos.x, metrics.workPos.y + metrics.topSectionHeight),
             ImVec2(state.emulation.gpuEnabled ? leftHalfWidth : metrics.workSize.x, bottomHeight),
             baseFlags, false, false});
        DrawScriptConsoleWindow(state, metrics.workPos, metrics.workSize,
                                metrics.topSectionHeight, baseFlags);
        state.crt.time = static_cast<float>(SDL_GetTicks()) / 1000.0F;
        DrawVRAMViewerWindow(
            state,
            {ImVec2(metrics.workPos.x + leftHalfWidth, metrics.workPos.y + metrics.topSectionHeight),
             ImVec2(metrics.workSize.x - leftHalfWidth, bottomHeight), baseFlags, false, false});
        DrawIDEWindow(state);
    }
};

class CompactTabbedLayout final : public ILayoutStrategy {
public:
    [[nodiscard]] LayoutMetrics ApplyViewportAndStyle(
        const ImGuiViewport& viewport, const LayoutStyleBasis& basis,
        ImGuiIO& io, ImGuiStyle& style) const override {
        const ImVec2 workPos = viewport.WorkPos;
        const ImVec2 workSize = viewport.WorkSize;
        const float topSectionHeight = workSize.y * 0.36F;
        float uiScale = 1.0F;

        if (workSize.y > 0.0F && workSize.x > 0.0F) {
            uiScale = std::clamp(workSize.x / 720.0F, 0.85F, 1.15F);
            io.FontGlobalScale = basis.compactFontScale * uiScale;
            style = basis.compactStyle;
            style.ScaleAllSizes(uiScale);
            style.FramePadding = ImVec2(std::max(style.FramePadding.x, 12.0F * uiScale),
                                        std::max(style.FramePadding.y, 8.0F * uiScale));
            style.ItemSpacing = ImVec2(std::max(style.ItemSpacing.x, 8.0F * uiScale),
                                       std::max(style.ItemSpacing.y, 8.0F * uiScale));
            style.TouchExtraPadding = ImVec2(4.0F, 4.0F);
        }

        return {workPos, workSize, topSectionHeight, uiScale};
    }

    void DrawWorkspace(Control::AppState& state, const LayoutMetrics& metrics,
                       ImGuiWindowFlags baseFlags) const override {
        if (!state.emulation.gpuEnabled && state.render.activeMobileTab == 1) {
            state.render.activeMobileTab = 0;
        }

        const float navHeight =
            ImGui::GetFrameHeight() + (ImGui::GetStyle().WindowPadding.y * 2.0F);
        ImGui::SetNextWindowPos(metrics.workPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(metrics.workSize.x, navHeight), ImGuiCond_Always);
        constexpr ImGuiWindowFlags navFlags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoBringToFrontOnFocus;
        if (ImGui::Begin("##MobileNavBar", nullptr, navFlags)) {
            if (ImGui::BeginTabBar("##MobileTabs")) {
                if (ImGui::BeginTabItem("Console")) {
                    state.render.activeMobileTab = 0;
                    ImGui::EndTabItem();
                }
                if (state.emulation.gpuEnabled) {
                    if (ImGui::BeginTabItem("VRAM")) {
                        state.render.activeMobileTab = 1;
                        ImGui::EndTabItem();
                    }
                }
                if (ImGui::BeginTabItem("Control")) {
                    state.render.activeMobileTab = 2;
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("LCD")) {
                    state.render.activeMobileTab = 3;
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("SID")) {
                    state.render.activeMobileTab = 4;
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::End();

        const WindowSlot contentSlot{
            ImVec2(metrics.workPos.x, metrics.workPos.y + navHeight),
            ImVec2(metrics.workSize.x, std::max(1.0F, metrics.workSize.y - navHeight)),
            baseFlags, false, true};

        switch (state.render.activeMobileTab) {
            case 0:
                DrawConsoleWindow(state, contentSlot);
                break;
            case 1:
                if (state.emulation.gpuEnabled) {
                    state.crt.time = static_cast<float>(SDL_GetTicks()) / 1000.0F;
                    DrawVRAMViewerWindow(state, contentSlot);
                }
                break;
            case 2:
                DrawControlWindow(state, contentSlot);
                break;
            case 3:
                DrawLCDWindow(state, contentSlot);
                break;
            case 4:
                DrawSIDViewerWindow(state, contentSlot);
                break;
            default:
                DrawConsoleWindow(state, contentSlot);
                break;
        }

        DrawScriptConsoleWindow(state, contentSlot.pos, contentSlot.size,
                                contentSlot.size.y, baseFlags);
        DrawIDEWindow(state);
    }
};

}  // namespace

const ILayoutStrategy& ResolveLayoutStrategy(Control::LayoutModeOverride overrideMode,
                                             ImVec2 viewportSize) noexcept {
    static const DesktopLayout desktopLayout;
    static const CompactTabbedLayout compactLayout;

    switch (overrideMode) {
        case Control::LayoutModeOverride::ForceDesktop:
            return desktopLayout;
        case Control::LayoutModeOverride::ForceTabbed:
            return compactLayout;
        case Control::LayoutModeOverride::Auto:
        default:
            return (viewportSize.x < 900.0F ||
                    (viewportSize.x < viewportSize.y && viewportSize.x < 1100.0F))
                       ? static_cast<const ILayoutStrategy&>(compactLayout)
                       : static_cast<const ILayoutStrategy&>(desktopLayout);
    }
}

}  // namespace GUI
