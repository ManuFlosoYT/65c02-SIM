#include "Frontend/GUI/Debugger/DebuggerHost.h"

#include <imgui.h>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/Control/SettingsController.h"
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

namespace GUI {

DebuggerHost::DebuggerHost()
    : panels_{
          std::make_unique<SettingsPanel>(),
          std::make_unique<DisassemblerPanel>(),
          std::make_unique<ProfilerPanel>(),
          std::make_unique<DebuggerPanel>(),
          std::make_unique<BreakpointPanel>(),
          std::make_unique<MemoryLayoutPanel>(),
          std::make_unique<DataInspectorPanel>(),
          std::make_unique<LogicAnalyzerPanel>(),
          std::make_unique<NetworkSnifferPanel>(),
          std::make_unique<MemoryScannerPanel>(),
      } {}

DebuggerHost::~DebuggerHost() = default;
DebuggerHost::DebuggerHost(DebuggerHost&&) noexcept = default;
DebuggerHost& DebuggerHost::operator=(DebuggerHost&&) noexcept = default;

IDebuggerPanel* DebuggerHost::FindPanel(Control::DebuggerMode mode) const noexcept {
    for (const auto& panel : panels_) {
        if (panel && panel->Mode() == mode) {
            return panel.get();
        }
    }
    return nullptr;
}

void DebuggerHost::SyncBackendAndTelemetry(Control::AppState& state, const TelemetryRequirements& desired) {
    Backend::IEmulatorBackend* current = state.backend.get();
    if (current != lastBackend_) {
        lastBackend_ = current;
        activeTelemetry_ = {};
        for (const auto& panel : panels_) {
            if (panel) {
                panel->OnBackendChanged(current);
            }
        }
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

void DebuggerHost::DrawModeButtons(Control::AppState& state, float sidebarWidth) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8, 6));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2));
    for (const auto& panel : panels_) {
        if (!panel) {
            continue;
        }
        const Control::DebuggerMode mode = panel->Mode();
        const bool selected = (state.debugger.mode == mode);
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        }
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
        const std::string title(panel->Title());
        if (ImGui::Button(title.c_str(), ImVec2(sidebarWidth, 0))) {
            state.debugger.mode = mode;
        }
        ImGui::PopStyleColor(2);
    }
    ImGui::PopStyleVar(2);
}

void DebuggerHost::DrawControlButtons(DebuggerContext& ctx, float sidebarWidth) {
    Control::AppState& state = ctx.state;
    const float buttonHeight = ImGui::GetFrameHeightWithSpacing();
    const float totalBottomSpace = (buttonHeight * 7.0F);
    const float horizontalPadding = 5.0F;
    const float adjustedWidth = sidebarWidth - (horizontalPadding * 2.0F);

    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - totalBottomSpace);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8, 6));

    const bool isPaused = state.backend ? state.backend->IsPaused() : true;
    ImGui::BeginDisabled(!state.rom.loaded || !state.backend);
    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button(isPaused ? "Run " : "Pause", ImVec2(adjustedWidth, 0))) {
        if (state.backend) {
            DebugExecutionController::ToggleRunPause(*state.backend);
        }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (!state.rom.loaded) {
            ImGui::TextUnformatted("Load a ROM to start execution.");
        } else if (isPaused) {
            ImGui::TextUnformatted("Resume CPU execution.");
        } else {
            ImGui::TextUnformatted("Pause CPU execution.");
        }
        ImGui::EndTooltip();
    }

    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button("Step", ImVec2(adjustedWidth, 0))) {
        if (state.backend) {
            DebugExecutionController::Step(*state.backend);
        }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (!state.rom.loaded) {
            ImGui::TextUnformatted("Load a ROM to step.");
        } else {
            ImGui::TextUnformatted("Execute a single CPU instruction.");
        }
        ImGui::EndTooltip();
    }

    const bool canStepBack = state.backend && state.backend->CanRewind() && state.backend->IsPaused();
    ImGui::BeginDisabled(!canStepBack);
    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button("Step Back", ImVec2(adjustedWidth, 0))) {
        if (state.backend) {
            DebugExecutionController::StepBack(*state.backend);
        }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (!canStepBack) {
            ImGui::TextUnformatted("Emulator must be paused and have history to step back.");
        } else {
            ImGui::TextUnformatted("Step back to previous CPU instruction.");
        }
        ImGui::EndTooltip();
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();

    ImGui::SetCursorPosX(horizontalPadding);
    if (ImGui::Button("Reset", ImVec2(adjustedWidth, 0))) {
        DebugExecutionController::Reset(ctx.session);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Reset CPU and system state.");
        ImGui::EndTooltip();
    }

    ImGui::Spacing();

    ImGui::SetCursorPosX(horizontalPadding);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    if (ImGui::Button("Exit", ImVec2(adjustedWidth, 0))) {
        state.debugger.open = false;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Close the debug menu.");
        ImGui::EndTooltip();
    }
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
}

void DebuggerHost::DrawSidebar(DebuggerContext& ctx, float sidebarWidth) {
    if (ImGui::BeginChild("DebugSidebar", ImVec2(sidebarWidth, 0), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoScrollbar)) {
        DrawModeButtons(ctx.state, sidebarWidth);
        DrawControlButtons(ctx, sidebarWidth);
    }
    ImGui::EndChild();
}

void DebuggerHost::Draw(Control::AppState& state,
                        Control::SessionController& session,
                        Control::SettingsController& settings) {
    if (!state.debugger.open) {
        SyncBackendAndTelemetry(state, {});
        return;
    }

    const ImVec2 vpSize = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowSize(ImVec2(vpSize.x * 0.75F, vpSize.y * 0.75F), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Debug Menu", &state.debugger.open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
        SyncBackendAndTelemetry(state, {});
        ImGui::End();
        return;
    }

    DebuggerContext ctx{state, session, settings, state.render.uiScale};
    const float sidebarWidth = 165.0F * ctx.uiScale;
    DrawSidebar(ctx, sidebarWidth);

    ImGui::SameLine();

    const float lineX = ImGui::GetCursorScreenPos().x - ImGui::GetStyle().ItemSpacing.x;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(lineX, ImGui::GetWindowPos().y),
                                        ImVec2(lineX, ImGui::GetWindowPos().y + ImGui::GetWindowHeight()),
                                        ImGui::GetColorU32(ImGuiCol_Separator), 1.0F);

    if (ImGui::BeginChild("DebugContent", ImVec2(0, 0), ImGuiChildFlags_None)) {
        IDebuggerPanel* activePanel = FindPanel(state.debugger.mode);
        SyncBackendAndTelemetry(state, activePanel != nullptr ? activePanel->Telemetry() : TelemetryRequirements{});
        if (activePanel != nullptr) {
            activePanel->Draw(ctx);
            SyncBackendAndTelemetry(state, activePanel->Telemetry());
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

}  // namespace GUI
