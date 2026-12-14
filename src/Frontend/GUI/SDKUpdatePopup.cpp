#include "Frontend/GUI/SDKUpdatePopup.h"

#include <imgui.h>

#include <string>

#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/PopupManager.h"

namespace GUI {

void DrawSDKUpdatePopup(Control::SDKState& sdk) {
    constexpr const char* popupId = "SDK Update Available";
    PopupManager::OpenModalIfIdle(popupId, sdk.showUpdatePopup);

    PopupManager::DrawCenteredModal(
        popupId, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize,
        [&sdk]() {
            ImGui::TextUnformatted("The extracted SDK is outdated or missing manifest info.");
            ImGui::NewLine();
            ImGui::TextUnformatted(("Extracted Version: " + (sdk.extractedVersion.empty() ? "Unknown" : sdk.extractedVersion)).c_str());
            ImGui::TextUnformatted(("Current Version:   " + std::string(PROJECT_VERSION)).c_str());
            ImGui::NewLine();

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.8F, 0.0F, 1.0F));
            ImGui::PushTextWrapPos(400.0F);
            ImGui::TextUnformatted("WARNING: Updating will completely DELETE the 'SDK/' directory and its contents before re-extracting. Any custom files stored there will be lost.");
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();

            ImGui::Separator();
            ImGui::NewLine();

            const float availWidth = ImGui::GetContentRegionAvail().x;
            const float btnWidth = (availWidth - ImGui::GetStyle().ItemSpacing.x) * 0.5F;

            if (ImGui::Button("Update SDK", ImVec2(btnWidth, 0))) {
                Control::SDKManager::ReinstallSDK(sdk);
                sdk.showUpdatePopup = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Ignore", ImVec2(btnWidth, 0))) {
                Control::SDKManager::ScanExtractedSDK(sdk);
                sdk.showUpdatePopup = false;
                ImGui::CloseCurrentPopup();
            }
        });
}

}  // namespace GUI
