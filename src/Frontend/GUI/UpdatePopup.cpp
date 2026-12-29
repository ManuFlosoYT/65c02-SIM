#include "Frontend/GUI/UpdatePopup.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>

#include "Frontend/Control/AppUpdater.h"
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
            if (ImGui::IsPopupOpen(popupId)) {
                if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                    ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
            }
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
            const float w1 = CalcButtonWidth("Auto-Download");
            const float w2 = CalcButtonWidth("Download Page");
            const float w3 = CalcButtonWidth("Ignore");
            const float minBtnTotal = w1 + w2 + w3 + spacing * 2.0F;
            const std::size_t maxMetaChars = std::max(update.downloadUrl.size(), std::size_t{64});
            const float metaWidth = ImGui::CalcTextSize("0").x * static_cast<float>(maxMetaChars) +
                                    style.FramePadding.x * 2.0F + CalcButtonWidth("Copied!") + spacing;
            const float maxViewportWidth = ImGui::GetMainViewport()->WorkSize.x * 0.85F;
            const float contentWidth = std::min(maxViewportWidth, std::max(minBtnTotal, metaWidth));

            ImGui::Dummy(ImVec2(contentWidth, 0.0F));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
            ImGui::TextUnformatted("A new version of SIM_65C02 is available!");
            ImGui::TextUnformatted(("Latest Version: " + update.latestVersionTag).c_str());
            ImGui::TextUnformatted(("Current Version: " + std::string(PROJECT_VERSION)).c_str());
            ImGui::NewLine();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.8F, 0.0F, 1.0F));
            ImGui::TextUnformatted(
                "WARNING: Please delete the SDK directory before updating to ensure a clean replacement.");
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();

            ImGui::NewLine();
            ImGui::Separator();
            ImGui::Spacing();

            DrawCopyableField("Expected Filename:", "##AppFilename", "##AppFilenameCopy",
                              update.expectedFilename, contentWidth);
            DrawCopyableField("Download URL:", "##AppDownloadUrl", "##AppDownloadUrlCopy",
                              update.downloadUrl, contentWidth);
            std::string_view shaDisplay = update.expectedSha256;
            if (shaDisplay.empty()) {
                shaDisplay = Control::AppUpdater::IsSha256FetchFinished() ? "Unavailable" : "Fetching...";
            }
            DrawCopyableField("SHA-256:", "##AppSha256", "##AppSha256Copy", shaDisplay, contentWidth);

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
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.3F, 0.3F, 1.0F));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + contentWidth);
                ImGui::TextUnformatted(errorMsg.data(), errorMsg.data() + errorMsg.size());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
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
                        ? "https://github.com/ManuFlosoYT/65c02-SIM/releases/latest"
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
