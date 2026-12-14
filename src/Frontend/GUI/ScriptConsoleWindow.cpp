#include "Frontend/GUI/ScriptConsoleWindow.h"

#include <imgui.h>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"

namespace GUI {

void DrawScriptConsoleWindow(Backend::IEmulatorBackend* backend, Control::ScriptState& script, float uiScale) {
    if (!script.showConsole) {
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(700.0F * uiScale, 400.0F * uiScale), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Script Console", &script.showConsole, ImGuiWindowFlags_NoCollapse)) {
        if (ImGui::Button("Clear")) {
            if (backend != nullptr) {
                backend->GetScriptEngine().ClearOutput();
            }
        }
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted("Clear script console output log");
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close")) {
            script.showConsole = false;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted("Close the script console window");
            ImGui::EndTooltip();
        }

        ImGui::Separator();

        ImGui::BeginChild("ScrollingRegion", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

        if (backend != nullptr) {
            auto output = backend->GetScriptEngine().GetOutput();
            for (const auto& line : output) {
                ImGui::TextUnformatted(line.c_str());
            }
        }

        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
            ImGui::SetScrollHereY(1.0F);
        }

        ImGui::EndChild();
    }
    ImGui::End();
}

}  // namespace GUI
