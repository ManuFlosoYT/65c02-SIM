#include "Frontend/GUI/UpdatePopup.h"

#include <imgui.h>

#include <string>

#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace GUI {

void DrawUpdatePopup(Control::UpdateState& update) {
    constexpr const char* popupId = "Update Available";
    if (update.available && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
        ImGui::OpenPopup(popupId);
    }

    PopupManager::DrawCenteredModal(
        popupId, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize,
        [&update]() {
            ImGui::TextUnformatted("A new version of SIM_65C02 is available!");
            ImGui::TextUnformatted(("Latest Version: " + update.latestVersionTag).c_str());
            ImGui::TextUnformatted(("Current Version: " + std::string(PROJECT_VERSION)).c_str());
            ImGui::NewLine();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.8F, 0.0F, 1.0F));
            ImGui::PushTextWrapPos(0.0F);
            ImGui::TextUnformatted("WARNING: Please delete the SDK directory before updating to ensure a clean replacement.");
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();

            ImGui::Separator();

            ImGui::NewLine();

            const float availWidth = ImGui::GetContentRegionAvail().x;
            const float btnWidth = (availWidth - ImGui::GetStyle().ItemSpacing.x) * 0.5F;

            if (ImGui::Button("Download", ImVec2(btnWidth, 0))) {
                Frontend::Platform::OpenURL("https://github.com/ManuFlosoYT/65c02-SIM/releases/latest");
                update.available = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Ignore", ImVec2(btnWidth, 0))) {
                update.available = false;
                ImGui::CloseCurrentPopup();
            }
        });
}

}  // namespace GUI
