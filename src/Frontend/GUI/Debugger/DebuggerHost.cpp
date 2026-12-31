#include "Frontend/GUI/Debugger/DebuggerHost.h"

#include <imgui.h>

#include <algorithm>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/GUI/Debugger/BreakpointWindow.h"
#include "Frontend/GUI/Debugger/DataInspectorWindow.h"
#include "Frontend/GUI/Debugger/DebugExecutionController.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/DebuggerWindow.h"
#include "Frontend/GUI/Debugger/DisassemblerWindow.h"
#include "Frontend/GUI/Debugger/LogicAnalyzerWindow.h"
#include "Frontend/GUI/Debugger/MemoryLayoutWindow.h"
#include "Frontend/GUI/Debugger/MemoryScannerWindow.h"
#include "Frontend/GUI/Debugger/NetworkSnifferWindow.h"
#include "Frontend/GUI/Debugger/ProfilerWindow.h"
#include "Frontend/GUI/Debugger/SettingsWindow.h"
#include "Frontend/GUI/ImGuiHelpers.h"

namespace GUI {

DebuggerHost::DebuggerHost() {
    panels_.reserve(10);
    panels_.push_back(std::make_unique<SettingsPanel>());
    panels_.push_back(std::make_unique<DisassemblerPanel>());
    panels_.push_back(std::make_unique<ProfilerPanel>());
    panels_.push_back(std::make_unique<DebuggerPanel>());
    panels_.push_back(std::make_unique<BreakpointPanel>());
    panels_.push_back(std::make_unique<MemoryLayoutPanel>());
    panels_.push_back(std::make_unique<DataInspectorPanel>());
    panels_.push_back(std::make_unique<LogicAnalyzerPanel>());
    panels_.push_back(std::make_unique<NetworkSnifferPanel>());
    panels_.push_back(std::make_unique<MemoryScannerPanel>());
}

DebuggerHost::~DebuggerHost() = default;
DebuggerHost::DebuggerHost(DebuggerHost&&) noexcept = default;
DebuggerHost& DebuggerHost::operator=(DebuggerHost&&) noexcept = default;

void DebuggerHost::NotifyBackendChanged(Backend::IEmulatorBackend* backend) {
    lastBackend_ = backend;
    activeTelemetry_ = {};
    for (const auto& panel : panels_) {
        if (panel) {
            panel->OnBackendChanged(backend);
        }
    }
}

IDebuggerPanel* DebuggerHost::FindPanel(Control::DebuggerMode mode) const noexcept {
    for (const auto& panel : panels_) {
        if (panel && panel->Mode() == mode) {
            return panel.get();
        }
    }
    return nullptr;
}

void DebuggerHost::SyncBackendAndTelemetry(Backend::IEmulatorBackend* current, const TelemetryRequirements& desired) {
    if (current != lastBackend_) {
        NotifyBackendChanged(current);
    }

    if (current == nullptr) {
        activeTelemetry_ = {};
        return;
    }

    if (desired.subroutineProfiler != activeTelemetry_.subroutineProfiler) {
        current->SetProfilingEnabled(desired.subroutineProfiler);
        activeTelemetry_.subroutineProfiler = desired.subroutineProfiler;
    }
    if (desired.busTelemetry != activeTelemetry_.busTelemetry) {
        current->SetHeatmapEnabled(desired.busTelemetry);
        activeTelemetry_.busTelemetry = desired.busTelemetry;
    }
    if (desired.logicAnalyzer != activeTelemetry_.logicAnalyzer) {
        current->SetLogicAnalyzerEnabled(desired.logicAnalyzer);
        activeTelemetry_.logicAnalyzer = desired.logicAnalyzer;
    }
}

void DebuggerHost::DrawModeButtons(DebuggerContext& ctx, float sidebarWidth) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0F * ctx.uiScale, 6.0F * ctx.uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0F, 2.0F * ctx.uiScale));
    for (const auto& panel : panels_) {
        if (!panel) {
            continue;
        }
        const Control::DebuggerMode mode = panel->Mode();
        const bool selected = (ctx.debugger.mode == mode);
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        }
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
        if (ImGui::Button(panel->Title(), ImVec2(sidebarWidth, 0))) {
            ctx.debugger.mode = mode;
        }
        ImGui::PopStyleColor(2);
    }
    ImGui::PopStyleVar(2);
}

void DebuggerHost::DrawControlButtons(DebuggerContext& ctx, float sidebarWidth) {
    const float buttonHeight = ImGui::GetFrameHeightWithSpacing();
    const float totalBottomSpace = (buttonHeight * 7.0F);
    const float horizontalPadding = 5.0F * ctx.uiScale;
    const float adjustedWidth = sidebarWidth - (horizontalPadding * 2.0F);

    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + ImGui::GetStyle().ItemSpacing.y,
                                  ImGui::GetWindowHeight() - totalBottomSpace));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0F * ctx.uiScale, 6.0F * ctx.uiScale));

    const bool isPaused = ctx.backend ? ctx.backend->IsPaused() : true;
    ImGui::BeginDisabled(!ctx.rom.loaded || !ctx.backend);
    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button(isPaused ? "Run " : "Pause", ImVec2(adjustedWidth, 0))) {
        if (ctx.backend) {
            DebugExecutionController::ToggleRunPause(*ctx.backend);
        }
    }
    ShowHoveredTooltip(!ctx.rom.loaded ? "Load a ROM to start execution."
                       : (isPaused     ? "Resume CPU execution."
                                       : "Pause CPU execution."),
                       ImGuiHoveredFlags_AllowWhenDisabled);

    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button("Step", ImVec2(adjustedWidth, 0))) {
        if (ctx.backend) {
            DebugExecutionController::Step(*ctx.backend);
        }
    }
    ShowHoveredTooltip(!ctx.rom.loaded ? "Load a ROM to step."
                                       : "Execute a single CPU instruction.",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    const bool canStepBack = ctx.backend && ctx.backend->CanRewind() && ctx.backend->IsPaused();
    ImGui::BeginDisabled(!canStepBack);
    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button("Step Back", ImVec2(adjustedWidth, 0))) {
        if (ctx.backend) {
            DebugExecutionController::StepBack(*ctx.backend);
        }
    }
    ShowHoveredTooltip(!canStepBack ? "Emulator must be paused and have history to step back."
                                    : "Step back to previous CPU instruction.",
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
    ImGui::EndDisabled();

    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button("Reset", ImVec2(adjustedWidth, 0))) {
        DebugExecutionController::Reset(ctx.romCartridge);
    }
    ShowHoveredTooltip("Reset CPU and system state.", ImGuiHoveredFlags_AllowWhenDisabled);

    ImGui::Spacing();

    ImGui::SetCursorPosX(horizontalPadding);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    if (ImGui::Button("Exit", ImVec2(adjustedWidth, 0))) {
        ctx.debugger.open = false;
    }
    ShowHoveredTooltip("Close the debug menu.", ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
}

void DebuggerHost::DrawSidebar(DebuggerContext& ctx, float sidebarWidth) {
    if (ImGui::BeginChild("DebugSidebar", ImVec2(sidebarWidth, 0), ImGuiChildFlags_None)) {
        DrawModeButtons(ctx, sidebarWidth);
        DrawControlButtons(ctx, sidebarWidth);
    }
    ImGui::EndChild();
}

void DebuggerHost::Draw(DebuggerContext& ctx) {
    if (!ctx.debugger.open) {
        SyncBackendAndTelemetry(ctx.backend, {});
        return;
    }

    const ImVec2 vpWork = ImGui::GetMainViewport()->WorkSize;
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(std::min(vpWork.x * 0.95F, 520.0F * ctx.uiScale), std::min(vpWork.y * 0.95F, 360.0F * ctx.uiScale)),
        ImVec2(vpWork.x * 0.96F, vpWork.y * 0.96F));
    ImGui::SetNextWindowSize(ImVec2(vpWork.x * 0.78F, vpWork.y * 0.80F), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Debug Menu", &ctx.debugger.open, ImGuiWindowFlags_NoCollapse)) {
        SyncBackendAndTelemetry(ctx.backend, {});
        ImGui::End();
        return;
    }

    const float sidebarWidth = 165.0F * ctx.uiScale;
    DrawSidebar(ctx, sidebarWidth);

    ImGui::SameLine();

    const float lineX = ImGui::GetCursorScreenPos().x - ImGui::GetStyle().ItemSpacing.x;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(lineX, ImGui::GetWindowPos().y),
                                        ImVec2(lineX, ImGui::GetWindowPos().y + ImGui::GetWindowHeight()),
                                        ImGui::GetColorU32(ImGuiCol_Separator), 1.0F);

    if (ImGui::BeginChild("DebugContent", ImVec2(0, 0), ImGuiChildFlags_None)) {
        IDebuggerPanel* activePanel = FindPanel(ctx.debugger.mode);
        SyncBackendAndTelemetry(ctx.backend, activePanel != nullptr ? activePanel->Telemetry() : TelemetryRequirements{});
        if (activePanel != nullptr) {
            activePanel->Draw(ctx);
            SyncBackendAndTelemetry(ctx.backend, activePanel->Telemetry());
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

}  // namespace GUI
