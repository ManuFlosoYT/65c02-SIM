#include "Frontend/GUI/SDKUpdatePopup.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>

#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/SDKDownloader.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace GUI {

namespace {

float CalcButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 4.0F;
}

void DrawCopyableField(const char* label,
                       const char* inputId,
                       const char* copyIdSuffix,
                       std::string_view value,
                       float totalWidth) {
    static std::string_view lastCopiedId;
    static double lastCopiedTime = -10.0;

    ImGui::TextUnformatted(label);
    std::array<char, 512> buf{};
    const size_t copyLen = std::min(value.size(), buf.size() - 1);
    std::memcpy(buf.data(), value.data(), copyLen);
    const float copyW = CalcButtonWidth("Copied!");
    const float inputW = std::max(120.0F, totalWidth - copyW - ImGui::GetStyle().ItemSpacing.x);
    ImGui::SetNextItemWidth(inputW);
    ImGui::InputText(inputId, buf.data(), buf.size(), ImGuiInputTextFlags_ReadOnly);
    ImGui::SameLine();

    const bool showCopied = (lastCopiedId == copyIdSuffix) && ((ImGui::GetTime() - lastCopiedTime) < 1.5);
    const std::string buttonLabel = std::string(showCopied ? "Copied!" : "Copy") + copyIdSuffix;
    if (showCopied) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35F, 0.95F, 0.45F, 1.0F));
    }
    if (ImGui::Button(buttonLabel.c_str(), ImVec2(copyW, 0))) {
        ImGui::SetClipboardText(buf.data());
        lastCopiedId = copyIdSuffix;
        lastCopiedTime = ImGui::GetTime();
    }
    if (showCopied) {
        ImGui::PopStyleColor();
    }
}

}  // namespace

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
        if (ImGui::IsPopupOpen(promptTitle)) {
            if (ImGui::BeginPopupModal(promptTitle, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
        }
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
            const float w1 = CalcButtonWidth(primaryLabel);
            const float w2 = CalcButtonWidth("Download Page");
            const float w3 = CalcButtonWidth("Ignore");
            const float minBtnTotal = w1 + w2 + w3 + spacing * 2.0F;
            const std::size_t maxMetaChars = std::max(sdk.downloadUrl.size(), std::size_t{64});
            const float metaWidth = ImGui::CalcTextSize("0").x * static_cast<float>(maxMetaChars) +
                                    style.FramePadding.x * 2.0F + CalcButtonWidth("Copied!") + spacing;
            const float maxViewportWidth = ImGui::GetMainViewport()->WorkSize.x * 0.85F;
            const float contentWidth = std::min(maxViewportWidth, std::max(minBtnTotal, metaWidth));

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

                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.8F, 0.0F, 1.0F));
                ImGui::TextUnformatted(
                    "WARNING: Updating will completely DELETE the 'SDK/' directory and its contents before "
                    "re-extracting. Any custom files stored there will be lost.");
                ImGui::PopStyleColor();
            }
            ImGui::PopTextWrapPos();

            ImGui::NewLine();
            ImGui::Separator();
            ImGui::Spacing();

            DrawCopyableField("Expected Filename:", "##SDKFilename", "##SDKFilenameCopy",
                              sdk.expectedFilename, contentWidth);
            if (!sdk.downloadUrl.empty()) {
                DrawCopyableField("Download URL:", "##SDKDownloadUrl", "##SDKDownloadUrlCopy",
                                  sdk.downloadUrl, contentWidth);
            }
            std::string_view shaDisplay = sdk.expectedSha256;
            if (shaDisplay.empty()) {
                shaDisplay = Control::SDKDownloader::IsSha256FetchFinished() ? "Unavailable" : "Fetching...";
            }
            DrawCopyableField("SHA-256:", "##SDKSha256", "##SDKSha256Copy", shaDisplay, contentWidth);

            if (dlStatus.active) {
                ImGui::Spacing();
                ImGui::ProgressBar(dlStatus.progress, ImVec2(contentWidth, 0.0F));
            }
            if (dlStatus.finished && !dlStatus.success && !dlStatus.error.empty()) {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.3F, 0.3F, 1.0F));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
                ImGui::TextUnformatted(dlStatus.error.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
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
            const float wOnce = CalcButtonWidth("Ignore Once");
            const float wPerm = CalcButtonWidth("Ignore Permanently");
            const float wBack = CalcButtonWidth("Back");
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
