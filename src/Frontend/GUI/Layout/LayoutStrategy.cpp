#include "Frontend/GUI/Layout/LayoutStrategy.h"

#include <algorithm>
#include <string>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/GUI/ConsoleWindow.h"
#include "Frontend/GUI/ControlWindow.h"
#include "Frontend/GUI/Debugger/DebuggerHost.h"
#include "Frontend/GUI/IDEWindow.h"
#include "Frontend/GUI/LCDWindow.h"
#include "Frontend/GUI/MIDI/MIDIWorkspaceWindow.h"
#include "Frontend/GUI/SIDViewerWindow.h"
#include "Frontend/GUI/ScriptConsoleWindow.h"
#include "Frontend/GUI/UIModules.h"
#include "Frontend/GUI/Video/VRAMViewerWindow.h"

namespace GUI {

namespace {

bool IsMidiWorkspaceActive(const WorkspaceContext& ctx) noexcept {
    return ctx.ide.open && ctx.ide.mode == Control::IDEMode::MIDI;
}

bool IsMidiAudioActive(const WorkspaceContext& ctx, const WorkspacePanels& panels) noexcept {
    return IsMidiWorkspaceActive(ctx) && panels.midi.IsAudioActive();
}

void DrawMidiWorkspace(WorkspaceContext& ctx,
                       WorkspacePanels& panels,
                       const LayoutMetrics& metrics,
                       ImGuiWindowFlags baseFlags) {
    const WindowSlot sidSlot{
        ImVec2(metrics.workPos.x + (metrics.workSize.x * Frontend::kLeftColumnRatio), metrics.workPos.y),
        ImVec2(metrics.workSize.x * (1.0F - Frontend::kLeftColumnRatio), metrics.topSectionHeight),
        baseFlags, false, false};
    panels.sidPanel.Draw(ctx.backend, ctx.emulation, ctx.render, panels.midi.IsAudioActive(), sidSlot);
    panels.midi.Draw(ctx.backend, ctx.ide, metrics.uiScale, ctx.romCartridge,
                     metrics.workPos, metrics.workSize, metrics.topSectionHeight, baseFlags);
    panels.debuggerHost.Draw(ctx.debuggerCtx);
}

auto MakeOpenIdeCallback(WorkspaceContext& ctx, WorkspacePanels& panels) {
    return [&ctx, &panels]() { panels.ide.ToggleOpen(ctx.ide); };
}

auto MakeOpenMidiFileCallback(WorkspaceContext& ctx, WorkspacePanels& panels) {
    return [&ctx, &panels](const std::string& filePath) {
        panels.midi.OpenFile(ctx.backend, ctx.ide, filePath);
    };
}

struct StyleCache {
    const ILayoutStrategy* strategy = nullptr;
    ImVec2 workPos{};
    ImVec2 workSize{};
    float fontScale = 0.0F;
    LayoutMetrics metrics{};
};

StyleCache& GetStyleCache() noexcept {
    static StyleCache cache;
    return cache;
}

bool MatchesStyleCache(const StyleCache& cache, const ILayoutStrategy* strategy,
                       const ImGuiViewport& viewport, float fontScale) noexcept {
    return cache.strategy == strategy &&
           cache.workPos.x == viewport.WorkPos.x && cache.workPos.y == viewport.WorkPos.y &&
           cache.workSize.x == viewport.WorkSize.x && cache.workSize.y == viewport.WorkSize.y &&
           cache.fontScale == fontScale;
}

class DesktopLayout final : public ILayoutStrategy {
public:
    [[nodiscard]] LayoutMetrics ApplyViewportAndStyle(
        const ImGuiViewport& viewport, const LayoutStyleBasis& basis,
        ImGuiIO& io, ImGuiStyle& style) const override {
        StyleCache& cache = GetStyleCache();
        if (MatchesStyleCache(cache, this, viewport, basis.desktopFontScale)) {
            return cache.metrics;
        }

        ImVec2 workPos = viewport.WorkPos;
        ImVec2 workSize = viewport.WorkSize;
        float topSectionHeight = workSize.y * Frontend::kTopSectionRatio;
        float uiScale = 1.0F;

        if (workSize.y > 0.0F && workSize.x > 0.0F) {
            constexpr float targetAspect = 16.0F / 9.0F;
            const float idealHeight = workSize.x / targetAspect;
            const float missingHeight = idealHeight - workSize.y;
            if (missingHeight > 0.0F && missingHeight <= idealHeight * 0.15F) {
                topSectionHeight = idealHeight * Frontend::kTopSectionRatio;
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
                topSectionHeight = workSize.y * Frontend::kTopSectionRatio;
            }

            uiScale = std::max(0.25F, workSize.x / 1920.0F);
            io.FontGlobalScale = basis.desktopFontScale * uiScale;
            style = basis.desktopStyle;
            style.ScaleAllSizes(uiScale);
        }

        const LayoutMetrics metrics{workPos, workSize, topSectionHeight, uiScale};
        cache = {this, viewport.WorkPos, viewport.WorkSize, basis.desktopFontScale, metrics};
        return metrics;
    }

    void DrawWorkspace(WorkspaceContext& ctx,
                       WorkspacePanels& panels,
                       const LayoutMetrics& metrics,
                       ImGuiWindowFlags baseFlags) const override {
        const bool midiActive = IsMidiWorkspaceActive(ctx);
        if (!midiActive || ctx.emulation.isRecordingVideo || !ctx.emulation.gpuEnabled) {
            panels.vramPanel.UpdateVideoFrame(ctx.backend, ctx.emulation, ctx.crt, ctx.render, panels.videoSurface);
        }

        if (midiActive) {
            DrawMidiWorkspace(ctx, panels, metrics, baseFlags);
            return;
        }

        const float mainColWidth = metrics.workSize.x * Frontend::kLeftColumnRatio;
        const float lcdHeight = metrics.workSize.y * 0.144F;
        const float controlHeight = metrics.topSectionHeight - lcdHeight;
        const float sidWidth = metrics.workSize.x - mainColWidth;
        const float leftHalfWidth = metrics.workSize.x * 0.5F;
        const float bottomHeight = metrics.workSize.y - metrics.topSectionHeight;
        const bool midiAudioActive = IsMidiAudioActive(ctx, panels);

        panels.controlPanel.Draw(
            ctx.backend, ctx.rom, ctx.emulation, ctx.script, ctx.romCartridge, ctx.recording, ctx.render,
            {metrics.workPos, ImVec2(mainColWidth, controlHeight),
             baseFlags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse,
             true, false});
        if (panels.controlPanel.ConsumeOpenSettingsRequest()) {
            ctx.debugger.open = true;
        }

        panels.lcdPanel.Draw(
            ctx.backend != nullptr ? ctx.backend->GetLCD().GetSnapshot() : Hardware::LCD::LCDSnapshot{},
            metrics.uiScale,
            {ImVec2(metrics.workPos.x, metrics.workPos.y + controlHeight),
             ImVec2(mainColWidth, lcdHeight), baseFlags, false, false});
        panels.sidPanel.Draw(
            ctx.backend, ctx.emulation, ctx.render, midiAudioActive,
            {ImVec2(metrics.workPos.x + mainColWidth, metrics.workPos.y),
             ImVec2(sidWidth, metrics.topSectionHeight), baseFlags, false, false});
        panels.consolePanel.Draw(
            ctx.backend, ctx.rom, ctx.sdk, ctx.render, ctx.romCartridge, MakeOpenIdeCallback(ctx, panels),
            {ImVec2(metrics.workPos.x, metrics.workPos.y + metrics.topSectionHeight),
             ImVec2(ctx.emulation.gpuEnabled ? leftHalfWidth : metrics.workSize.x, bottomHeight),
             baseFlags, false, false});
        panels.scriptConsolePanel.Draw(ctx.backend, ctx.script, metrics.uiScale);
        panels.vramPanel.Draw(
            ctx.backend, ctx.rom, ctx.emulation, ctx.render, panels.videoSurface,
            {ImVec2(metrics.workPos.x + leftHalfWidth, metrics.workPos.y + metrics.topSectionHeight),
             ImVec2(metrics.workSize.x - leftHalfWidth, bottomHeight), baseFlags, false, false});
        panels.ide.Draw(ctx.backend, ctx.ide, ctx.rom, ctx.emulation, metrics.uiScale,
                        ctx.romCartridge, ctx.storage, MakeOpenMidiFileCallback(ctx, panels));
        panels.debuggerHost.Draw(ctx.debuggerCtx);
    }
};

class CompactTabbedLayout final : public ILayoutStrategy {
public:
    [[nodiscard]] LayoutMetrics ApplyViewportAndStyle(
        const ImGuiViewport& viewport, const LayoutStyleBasis& basis,
        ImGuiIO& io, ImGuiStyle& style) const override {
        StyleCache& cache = GetStyleCache();
        if (MatchesStyleCache(cache, this, viewport, basis.compactFontScale)) {
            return cache.metrics;
        }

        const ImVec2 workPos = viewport.WorkPos;
        const ImVec2 workSize = viewport.WorkSize;
        const float topSectionHeight = workSize.y * Frontend::kTopSectionRatio;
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

        const LayoutMetrics metrics{workPos, workSize, topSectionHeight, uiScale};
        cache = {this, viewport.WorkPos, viewport.WorkSize, basis.compactFontScale, metrics};
        return metrics;
    }

    void DrawWorkspace(WorkspaceContext& ctx,
                       WorkspacePanels& panels,
                       const LayoutMetrics& metrics,
                       ImGuiWindowFlags baseFlags) const override {
        const bool midiActive = IsMidiWorkspaceActive(ctx);
        const bool vramVisible = !midiActive && ctx.render.activeMobileTab == Control::CompactTab::VRAM;
        if (vramVisible || ctx.emulation.isRecordingVideo || !ctx.emulation.gpuEnabled) {
            panels.vramPanel.UpdateVideoFrame(ctx.backend, ctx.emulation, ctx.crt, ctx.render, panels.videoSurface);
        }

        if (midiActive) {
            DrawMidiWorkspace(ctx, panels, metrics, baseFlags);
            return;
        }

        if (!ctx.emulation.gpuEnabled && ctx.render.activeMobileTab == Control::CompactTab::VRAM) {
            ctx.render.activeMobileTab = Control::CompactTab::Console;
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
                    ctx.render.activeMobileTab = Control::CompactTab::Console;
                    ImGui::EndTabItem();
                }
                if (ctx.emulation.gpuEnabled) {
                    if (ImGui::BeginTabItem("VRAM")) {
                        ctx.render.activeMobileTab = Control::CompactTab::VRAM;
                        ImGui::EndTabItem();
                    }
                }
                if (ImGui::BeginTabItem("Control")) {
                    ctx.render.activeMobileTab = Control::CompactTab::Control;
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("LCD")) {
                    ctx.render.activeMobileTab = Control::CompactTab::LCD;
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("SID")) {
                    ctx.render.activeMobileTab = Control::CompactTab::SID;
                    ImGui::EndTabItem();
                }
                if (ImGui::TabItemButton("Debug", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) {
                    ctx.debugger.open = !ctx.debugger.open;
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::End();

        const WindowSlot contentSlot{
            ImVec2(metrics.workPos.x, metrics.workPos.y + navHeight),
            ImVec2(metrics.workSize.x, std::max(1.0F, metrics.workSize.y - navHeight)),
            baseFlags, false, true};
        const bool midiAudioActive = IsMidiAudioActive(ctx, panels);

        switch (ctx.render.activeMobileTab) {
            case Control::CompactTab::Console:
                panels.consolePanel.Draw(ctx.backend, ctx.rom, ctx.sdk, ctx.render, ctx.romCartridge,
                                         MakeOpenIdeCallback(ctx, panels), contentSlot);
                break;
            case Control::CompactTab::VRAM:
                if (ctx.emulation.gpuEnabled) {
                    panels.vramPanel.Draw(ctx.backend, ctx.rom, ctx.emulation, ctx.render,
                                          panels.videoSurface, contentSlot);
                }
                break;
            case Control::CompactTab::Control:
                panels.controlPanel.Draw(ctx.backend, ctx.rom, ctx.emulation, ctx.script, ctx.romCartridge,
                                         ctx.recording, ctx.render, contentSlot);
                if (panels.controlPanel.ConsumeOpenSettingsRequest()) {
                    ctx.debugger.open = true;
                }
                break;
            case Control::CompactTab::LCD:
                panels.lcdPanel.Draw(
                    ctx.backend != nullptr ? ctx.backend->GetLCD().GetSnapshot() : Hardware::LCD::LCDSnapshot{},
                    metrics.uiScale, contentSlot);
                break;
            case Control::CompactTab::SID:
                panels.sidPanel.Draw(ctx.backend, ctx.emulation, ctx.render, midiAudioActive, contentSlot);
                break;
            default:
                panels.consolePanel.Draw(ctx.backend, ctx.rom, ctx.sdk, ctx.render, ctx.romCartridge,
                                         MakeOpenIdeCallback(ctx, panels), contentSlot);
                break;
        }

        panels.scriptConsolePanel.Draw(ctx.backend, ctx.script, metrics.uiScale);
        panels.ide.Draw(ctx.backend, ctx.ide, ctx.rom, ctx.emulation, metrics.uiScale,
                        ctx.romCartridge, ctx.storage, MakeOpenMidiFileCallback(ctx, panels));
        panels.debuggerHost.Draw(ctx.debuggerCtx);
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
