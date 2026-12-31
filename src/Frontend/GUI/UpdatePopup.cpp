#include "Frontend/GUI/UpdatePopup.h"

#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>

#include "Frontend/Control/AppUpdater.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace GUI {

void DrawUpdatePopup(Control::UpdateState& update, bool& requestExit) {
    constexpr const char* popupId = "Update Available";

    if (update.expectedSha256.empty()) {
        if (std::string fetched = Control::AppUpdater::GetFetchedSha256(); !fetched.empty()) {
            update.expectedSha256 = std::move(fetched);
        }
    }

    const auto dlStatus = Control::AppUpdater::GetStatus();
    if (dlStatus.finished && dlStatus.success) {
        std::string replaceErr;
        if (Frontend::Platform::ReplaceExecutableAndRestart(dlStatus.downloadedPath, replaceErr)) {
            Control::AppUpdater::ResetStatus();
            update.available.store(false, std::memory_order_release);
            requestExit = true;
            ClosePopupModalIfOpen(popupId);
            return;
        }
        std::error_code ec;
        std::filesystem::remove(dlStatus.downloadedPath, ec);
        update.replaceError = std::move(replaceErr);
        Control::AppUpdater::ResetStatus();
    }

    if (update.available.load(std::memory_order_acquire) &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
        ImGui::OpenPopup(popupId);
    }

    PopupManager::DrawCenteredModal(
        popupId, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize,
        [&]() {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float spacing = style.ItemSpacing.x;
            const float w1 = CalcButtonWidth("Auto-Download", 4.0F);
            const float w2 = CalcButtonWidth("Download Page", 4.0F);
            const float w3 = CalcButtonWidth("Ignore", 4.0F);
            const float minBtnTotal = w1 + w2 + w3 + spacing * 2.0F;
            const float copyW = CalcButtonWidth("Copied!", 4.0F);
            const std::size_t maxMetaChars = std::max(update.downloadUrl.size(), std::size_t{64});
            const float metaWidth = ImGui::CalcTextSize("0").x * static_cast<float>(maxMetaChars) +
                                    style.FramePadding.x * 2.0F + copyW + spacing;
            const float maxViewportWidth = ImGui::GetMainViewport()->WorkSize.x * 0.85F;
            const float contentWidth = std::min(maxViewportWidth, std::max(minBtnTotal, metaWidth));
            const float fieldInputWidth = std::max(120.0F, contentWidth - copyW - spacing);

            ImGui::Dummy(ImVec2(contentWidth, 0.0F));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
            ImGui::TextUnformatted("A new version of SIM_65C02 is available!");
            ImGui::TextUnformatted(("Latest Version: " + update.latestVersionTag).c_str());
            ImGui::TextUnformatted(("Current Version: " + std::string(PROJECT_VERSION)).c_str());
            ImGui::NewLine();
            DrawColoredText(Theme::Warning,
                            "WARNING: Please delete the SDK directory before updating to ensure a clean replacement.");
            ImGui::PopTextWrapPos();

            ImGui::NewLine();
            ImGui::Separator();
            ImGui::Spacing();

            DrawCopyableField("Expected Filename:", update.expectedFilename, "AppFilename", fieldInputWidth);
            DrawCopyableField("Download URL:", update.downloadUrl, "AppDownloadUrl", fieldInputWidth);
            std::string shaDisplay = update.expectedSha256;
            if (shaDisplay.empty()) {
                shaDisplay = Control::AppUpdater::IsSha256FetchFinished() ? "Unavailable" : "Fetching...";
            }
            DrawCopyableField("SHA-256:", shaDisplay, "AppSha256", fieldInputWidth);

            const bool canSelfUpdate = Frontend::Platform::CanSelfUpdate();
            if (!canSelfUpdate) {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[ImGuiCol_TextDisabled]);
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
                ImGui::TextUnformatted(
                    "Auto-download is unavailable for read-only/Flatpak installations. "
                    "Use Download Page or your package manager.");
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
            }

            if (dlStatus.active) {
                ImGui::Spacing();
                ImGui::ProgressBar(dlStatus.progress, ImVec2(contentWidth, 0.0F));
            }
            const std::string_view errorMsg =
                !update.replaceError.empty()
                    ? std::string_view(update.replaceError)
                    : (dlStatus.finished && !dlStatus.success ? std::string_view(dlStatus.error)
                                                              : std::string_view{});
            if (!errorMsg.empty()) {
                ImGui::Spacing();
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
                DrawColoredText(Theme::Error, errorMsg);
                ImGui::PopTextWrapPos();
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::NewLine();

            const float extra = std::max(0.0F, (contentWidth - minBtnTotal) / 3.0F);

            ImGui::BeginDisabled(dlStatus.active || !canSelfUpdate);
            if (ImGui::Button("Auto-Download", ImVec2(w1 + extra, 0))) {
                update.replaceError.clear();
                Control::AppUpdater::StartDownload(
                    update.downloadUrl, update.expectedSha256,
                    Frontend::Platform::GetExecutableDirectory() / (update.expectedFilename + ".update.tmp"));
            }
            ImGui::SetItemDefaultFocus();
            ImGui::EndDisabled();

            ImGui::SameLine();
            if (ImGui::Button("Download Page", ImVec2(w2 + extra, 0))) {
                Frontend::Platform::OpenURL(
                    update.releasePageUrl.empty()
                        ? (std::string(Frontend::kRepoBaseUrl) + "/releases/latest")
                        : update.releasePageUrl);
            }
            ImGui::SameLine();
            if (ImGui::Button("Ignore", ImVec2(w3 + extra, 0))) {
                Control::AppUpdater::Cancel();
                Control::AppUpdater::ResetStatus();
                update.replaceError.clear();
                update.available.store(false, std::memory_order_release);
                ImGui::CloseCurrentPopup();
            }
        });
}

}  // namespace GUI
