#include "Frontend/GUI/BackendErrorPopup.h"

#include <imgui.h>

#include <string>

#include "Backend/BackendError.h"
#include "Frontend/Control/BackendLifecycleController.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformInput.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace GUI {

void DrawBackendErrorPopup(Backend::BackendErrorState& errorState,
                           Control::BackendLifecycleController& lifecycle,
                           int cachedSidSampleRate,
                           float uiScale,
                           bool& requestExit) {
    if (!errorState.active) {
        return;
    }

    constexpr const char* popupId = "Backend Error";
    if (!ImGui::IsPopupOpen(popupId)) {
        ImGui::OpenPopup(popupId);
    }

    PopupManager::DrawCenteredModal(
        popupId, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove,
        [&errorState, &lifecycle, cachedSidSampleRate, uiScale, &requestExit]() {
            DrawColoredText(Theme::Error, "A backend error has been detected:");
            ImGui::Spacing();

            ImGui::TextWrapped("%s", errorState.summary.c_str());
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::TextUnformatted("Stack Trace:");
            const float scale = uiScale > 0.0F ? uiScale : 1.0F;
            const ImVec2 boxSize(560.0F * scale, 180.0F * scale);

            std::string traceText = errorState.stackTrace.empty()
                                        ? "No stack trace available."
                                        : errorState.stackTrace;

            ImGui::InputTextMultiline("##error_stacktrace", traceText.data(), traceText.size() + 1,
                                      boxSize, ImGuiInputTextFlags_ReadOnly);

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("Copy Error")) {
                const std::string payload = "Summary: " + errorState.summary +
                                            "\n\nStack Trace:\n" + errorState.stackTrace;
                Frontend::Platform::SetClipboardText(payload);
            }

            ImGui::SameLine();
            if (ImGui::Button("Report Issue")) {
                Frontend::Platform::OpenURL(std::string(Frontend::kRepoBaseUrl) + "/issues");
            }

            if (!errorState.isFatal) {
                ImGui::SameLine();
                if (ImGui::Button("Ignore Error")) {
                    errorState.Clear();
                    ImGui::CloseCurrentPopup();
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Restart Backend")) {
                if (lifecycle.RecreateBackend(cachedSidSampleRate)) {
                    errorState.Clear();
                    ImGui::CloseCurrentPopup();
                }
            }

            ImGui::SameLine();
            if (ImGui::Button("Exit Application")) {
                requestExit = true;
                ImGui::CloseCurrentPopup();
            }
        });
}

}  // namespace GUI
