#include "Frontend/GUI/SDKUpdatePopup.h"

#include <imgui.h>

#include <algorithm>
#include <string>

#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/SDKDownloader.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace GUI {

void DrawSDKUpdatePopup(Control::SDKState& sdk,
                        Control::EmulationState& emulation,
                        const Control::CRTParams& crt) {
    const bool isMissing = (sdk.promptMode == Control::SDKPromptMode::Missing);
    const char* promptTitle =
        isMissing ? "SDK Not Found###SDKPromptModal" : "SDK Update Available###SDKPromptModal";
    constexpr const char* ignoreConfirmTitle = "Ignore SDK Warning?###SDKIgnoreConfirmModal";

    if (sdk.expectedSha256.empty()) {
        if (std::string fetched = Control::SDKDownloader::GetFetchedSha256(); !fetched.empty()) {
            sdk.expectedSha256 = std::move(fetched);
        }
    }

    const auto dlStatus = Control::SDKDownloader::GetStatus();
    if (dlStatus.finished && dlStatus.success) {
        Control::SDKManager::ReinstallSDK(sdk);
        Control::SDKDownloader::ResetStatus();
        sdk.promptMode = Control::SDKPromptMode::None;
        sdk.showUpdatePopup = false;
        ClosePopupModalIfOpen(promptTitle);
        return;
    }

    PopupManager::OpenModalIfIdle(promptTitle, sdk.showUpdatePopup);

    PopupManager::DrawCenteredModal(
        promptTitle, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize,
        [&]() {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float spacing = style.ItemSpacing.x;
            const bool useAutoDownload = isMissing || !Control::SDKInstaller::HasLocalSDKArchive();
            const char* primaryLabel = useAutoDownload ? "Auto-Download" : "Update SDK";
            const float w1 = CalcButtonWidth(primaryLabel, 4.0F);
            const float w2 = CalcButtonWidth("Download Page", 4.0F);
            const float w3 = CalcButtonWidth("Ignore", 4.0F);
            const float minBtnTotal = w1 + w2 + w3 + spacing * 2.0F;
            const float copyW = CalcButtonWidth("Copied!", 4.0F);
            const std::size_t maxMetaChars = std::max(sdk.downloadUrl.size(), std::size_t{64});
            const float metaWidth = ImGui::CalcTextSize("0").x * static_cast<float>(maxMetaChars) +
                                    style.FramePadding.x * 2.0F + copyW + spacing;
            const float maxViewportWidth = ImGui::GetMainViewport()->WorkSize.x * 0.85F;
            const float contentWidth = std::min(maxViewportWidth, std::max(minBtnTotal, metaWidth));
            const float fieldInputWidth = std::max(120.0F, contentWidth - copyW - spacing);

            ImGui::Dummy(ImVec2(contentWidth, 0.0F));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
            if (isMissing) {
                ImGui::TextUnformatted("No SDK installation or local SDK.zip archive was found.");
                ImGui::TextUnformatted("It is recommended to download the SDK for examples, libraries, and tools.");
            } else {
                ImGui::TextUnformatted("The extracted SDK is outdated or missing manifest info.");
                ImGui::NewLine();
                ImGui::TextUnformatted(
                    ("Extracted Version: " + (sdk.extractedVersion.empty() ? "Unknown" : sdk.extractedVersion))
                        .c_str());
                ImGui::TextUnformatted(("Current Version:   " + std::string(PROJECT_VERSION)).c_str());
                ImGui::NewLine();

                DrawColoredText(Theme::Warning,
                                "WARNING: Updating will completely DELETE the 'SDK/' directory and its contents before "
                                "re-extracting. Any custom files stored there will be lost.");
            }
            ImGui::PopTextWrapPos();

            ImGui::NewLine();
            ImGui::Separator();
            ImGui::Spacing();

            DrawCopyableField("Expected Filename:", sdk.expectedFilename, "SDKFilename", fieldInputWidth);
            if (!sdk.downloadUrl.empty()) {
                DrawCopyableField("Download URL:", sdk.downloadUrl, "SDKDownloadUrl", fieldInputWidth);
            }
            std::string shaDisplay = sdk.expectedSha256;
            if (shaDisplay.empty()) {
                shaDisplay = Control::SDKDownloader::IsSha256FetchFinished() ? "Unavailable" : "Fetching...";
            }
            DrawCopyableField("SHA-256:", shaDisplay, "SDKSha256", fieldInputWidth);

            if (dlStatus.active) {
                ImGui::Spacing();
                ImGui::ProgressBar(dlStatus.progress, ImVec2(contentWidth, 0.0F));
            }
            if (dlStatus.finished && !dlStatus.success && !dlStatus.error.empty()) {
                ImGui::Spacing();
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
                DrawColoredText(Theme::Error, dlStatus.error);
                ImGui::PopTextWrapPos();
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::NewLine();

            const float extra = std::max(0.0F, (contentWidth - minBtnTotal) / 3.0F);

            ImGui::BeginDisabled(dlStatus.active);
            if (useAutoDownload) {
                if (ImGui::Button(primaryLabel, ImVec2(w1 + extra, 0))) {
                    Control::SDKDownloader::StartDownload(
                        sdk.downloadUrl, sdk.expectedSha256,
                        Frontend::Platform::GetAppDataDirectory() / sdk.expectedFilename);
                }
            } else {
                if (ImGui::Button(primaryLabel, ImVec2(w1 + extra, 0))) {
                    Control::SDKManager::ReinstallSDK(sdk);
                    sdk.promptMode = Control::SDKPromptMode::None;
                    sdk.showUpdatePopup = false;
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SetItemDefaultFocus();
            ImGui::EndDisabled();

            ImGui::SameLine();
            if (ImGui::Button("Download Page", ImVec2(w2 + extra, 0))) {
                if (!sdk.releasePageUrl.empty()) {
                    Frontend::Platform::OpenURL(sdk.releasePageUrl);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Ignore", ImVec2(w3 + extra, 0))) {
                Control::SDKDownloader::Cancel();
                Control::SDKDownloader::ResetStatus();
                sdk.showIgnoreConfirmPopup = true;
                ImGui::CloseCurrentPopup();
            }
        });

    PopupManager::OpenModalIfIdle(ignoreConfirmTitle, sdk.showIgnoreConfirmPopup);

    PopupManager::DrawCenteredModal(
        ignoreConfirmTitle, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize,
        [&]() {
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float wOnce = CalcButtonWidth("Ignore Once", 4.0F);
            const float wPerm = CalcButtonWidth("Ignore Permanently", 4.0F);
            const float wBack = CalcButtonWidth("Back", 4.0F);
            const float totalBtnWidth = wOnce + wPerm + wBack + spacing * 2.0F;
            const char* question = isMissing
                                       ? "Are you sure you want to continue without installing the SDK?"
                                       : "Are you sure you want to continue without updating the SDK?";
            const float maxViewportWidth = ImGui::GetMainViewport()->WorkSize.x * 0.85F;
            const float confirmWidth =
                std::min(maxViewportWidth, std::max(totalBtnWidth, ImGui::CalcTextSize(question).x));

            ImGui::Dummy(ImVec2(confirmWidth, 0.0F));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + confirmWidth);
            ImGui::TextUnformatted(question);
            ImGui::PopTextWrapPos();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::NewLine();

            const float extra = std::max(0.0F, (confirmWidth - totalBtnWidth) / 3.0F);

            if (ImGui::Button("Ignore Once", ImVec2(wOnce + extra, 0))) {
                if (!isMissing) {
                    Control::SDKManager::ScanExtractedSDK(sdk);
                }
                sdk.promptMode = Control::SDKPromptMode::None;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Ignore Permanently", ImVec2(wPerm + extra, 0))) {
                if (isMissing) {
                    emulation.ignoreMissingSdk = true;
                    sdk.ignoreMissingPermanently = true;
                } else {
                    emulation.ignoreOutdatedSdk = true;
                    sdk.ignoreOutdatedPermanently = true;
                }
                Control::ConfigManager::Save(emulation, crt);
                if (!isMissing) {
                    Control::SDKManager::ScanExtractedSDK(sdk);
                }
                sdk.promptMode = Control::SDKPromptMode::None;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Back", ImVec2(wBack + extra, 0))) {
                sdk.showUpdatePopup = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SetItemDefaultFocus();
        });

    PopupManager::OpenModalIfIdle(promptTitle, sdk.showUpdatePopup);
}

}  // namespace GUI
