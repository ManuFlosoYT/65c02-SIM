#include "Frontend/GUI/PopupManager.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/StorageScriptController.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/BackendErrorPopup.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/SDKBrowserPopup.h"
#include "Frontend/GUI/SDKUpdatePopup.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/GUI/UpdatePopup.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Hardware/Core/Emulator/SavestateManager.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI::PopupManager {

namespace {

constexpr ImGuiWindowFlags kAutoResizeModalFlags =
    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove;

void DrawSimpleOkModal(const char* popupId, bool& triggerFlag, const char* message, float uiScale) {
    OpenModalIfIdle(popupId, triggerFlag);
    DrawCenteredModal(popupId, kAutoResizeModalFlags, [message, uiScale]() {
        ImGui::TextUnformatted(message);
        if (ImGui::Button("OK", ImVec2(std::max(120.0F * uiScale, CalcButtonWidth("OK")), 0.0F))) {
            ImGui::CloseCurrentPopup();
        }
    });
}

void DrawROMAndStatePopups(const Backend::IEmulatorBackend* backend, Control::PopupState& popups, float uiScale) {
    DrawSimpleOkModal("ErrorLoadingROM", popups.showErrorLoadingRom,
                      "Error loading ROM. Please check the file.", uiScale);
    DrawSimpleOkModal("ErrorSavingState", popups.showErrorSavingState,
                      "Error saving state. Please check your permissions.", uiScale);

    OpenModalIfIdle("SavestateFeedback", popups.showSavestateFeedback);
    DrawCenteredModal("SavestateFeedback", kAutoResizeModalFlags, [backend, uiScale]() {
        const auto result =
            backend != nullptr ? backend->GetLastLoadResult() : Core::SavestateLoadResult::GenericError;
        if (result == Core::SavestateLoadResult::VersionMismatch || result == Core::SavestateLoadResult::HashMismatch) {
            DrawColoredText(Theme::Warning, "Warning: Savestate compatibility issue");
            if (result == Core::SavestateLoadResult::VersionMismatch) {
                ImGui::TextUnformatted("Version mismatch detected:");
                ImGui::Bullet();
                const std::string savedVer = backend != nullptr ? backend->GetLastLoadVersion() : "unknown";
                ImGui::TextUnformatted(std::format("Saved: {}", savedVer).c_str());
                ImGui::Bullet();
                ImGui::TextUnformatted(std::format("Current: {}", PROJECT_VERSION).c_str());
            } else {
                ImGui::TextUnformatted(
                    "Hash mismatch. The data might be modified or "
                    "corrupt.");
            }
            ImGui::TextUnformatted(
                "The state was loaded, but some things might not work "
                "correctly.");
        } else if (result == Core::SavestateLoadResult::StructuralError) {
            DrawColoredText(Theme::Error, "Error: Failed to load state");
            ImGui::TextUnformatted("The data is structurally incompatible or corrupted.");
        } else {
            ImGui::TextUnformatted("An unknown error occurred while loading the state.");
        }

        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(std::max(120.0F * uiScale, CalcButtonWidth("OK")), 0.0F))) {
            ImGui::CloseCurrentPopup();
        }
    });
}

void DrawSDCardPopups(Control::PopupState& popups, Control::StorageScriptController& storage, float uiScale) {
    OpenModalIfIdle("SD Card Disabled", popups.sdCardDisabled);
    DrawCenteredModal("SD Card Disabled", kAutoResizeModalFlags, [uiScale]() {
        ImGui::TextUnformatted("The SD Card device is currently disabled in the Memory Layout.");
        ImGui::TextUnformatted("Please enable it in the Memory Layout (Debugger -> Memory Layout) to use it.");
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(std::max(120.0F * uiScale, CalcButtonWidth("OK")), 0.0F))) {
            ImGui::CloseCurrentPopup();
        }
    });

    OpenModalIfIdle("SD Card Web Warning", popups.sdCardWebWarning);
    DrawCenteredModal("SD Card Web Warning", kAutoResizeModalFlags, [uiScale]() {
        ImGui::TextUnformatted("SD Card Mounted (Web Port)");
        ImGui::Separator();
        ImGui::TextUnformatted("Due to browser security limitations, changes made to the SD card");
        ImGui::TextUnformatted("are stored in a virtual filesystem and NOT synced to your local file.");
        ImGui::Spacing();
        ImGui::TextUnformatted("To save your changes, you MUST use 'Unmount & Save (Download)'");
        ImGui::TextUnformatted("or the 'Save Changes' button in the Control Window.");
        ImGui::Spacing();
        if (ImGui::Button("I Understand", ImVec2(std::max(120.0F * uiScale, CalcButtonWidth("I Understand")), 0.0F))) {
            ImGui::CloseCurrentPopup();
        }
    });

    OpenModalIfIdle("SD Folder Deletion Warning", popups.sdCardMountSentinelWarning);
    DrawCenteredModal("SD Folder Deletion Warning", kAutoResizeModalFlags, [&popups, &storage]() {
        const std::string sentinelLine =
            std::format("The sentinel file '{}' was not found in:", Hardware::kSdMountSentinel);
        const std::string createBtnLabel =
            std::format("Create {} & Allow Deletion", Hardware::kSdMountSentinel);
        ImGui::TextUnformatted(sentinelLine.c_str());
        ImGui::TextUnformatted(popups.sdCardPendingMountFolder.c_str());
        ImGui::Spacing();
        ImGui::TextUnformatted("Without this file, file deletions on the host will be restricted to prevent accidental data loss.");
        ImGui::Spacing();
        if (ImGui::Button(createBtnLabel.c_str())) {
            storage.ConfirmMountFolder(true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Mount with Deletions Restricted")) {
            storage.ConfirmMountFolder(false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            popups.sdCardPendingMountFolder.clear();
            ImGui::CloseCurrentPopup();
        }
    });
}

void DrawCartridgePopups(const Backend::IEmulatorBackend* backend,
                         Control::PopupState& popups,
                         Control::RomCartridgeController& romCartridge,
                         float uiScale) {
    OpenModalIfIdle("Cartridge Loaded", popups.showCartridgeLoaded);
    DrawCenteredModal("Cartridge Loaded", kAutoResizeModalFlags, [backend, uiScale]() {
        if (backend != nullptr && backend->GetCartridge().loaded) {
            const auto& cart = backend->GetCartridge();
            const std::string nameLine = "Name: " + cart.metadata.name;
            const std::string authorLine = "Author: " + cart.metadata.author;
            const std::string versionLine = "Version: " + cart.metadata.version;
            ImGui::TextUnformatted(nameLine.c_str());
            ImGui::TextUnformatted(authorLine.c_str());
            ImGui::TextUnformatted(versionLine.c_str());
            ImGui::Separator();
            ImGui::TextUnformatted(cart.metadata.description.c_str());
        }
        ImGui::Separator();
        if (ImGui::Button("OK", ImVec2(std::max(120.0F * uiScale, CalcButtonWidth("OK")), 0.0F))) {
            ImGui::CloseCurrentPopup();
        }
    });

    OpenModalIfIdle("Save SD Card Changes?###CartridgeSDSavePrompt", popups.showCartridgeSavePrompt);
    DrawCenteredModal("Save SD Card Changes?###CartridgeSDSavePrompt", kAutoResizeModalFlags, [&popups, &romCartridge]() {
        ImGui::TextUnformatted("The SD card data in the cartridge has been modified.");
        ImGui::TextUnformatted("Do you want to save changes back to the cartridge (.65c)?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const float availWidth = ImGui::GetContentRegionAvail().x;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float btnWidth = (availWidth - spacing * 2.0F) / 3.0F;

        if (ImGui::Button("Save", ImVec2(btnWidth, 0))) {
            romCartridge.ConfirmCartridgeAction(true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't Save", ImVec2(btnWidth, 0))) {
            romCartridge.ConfirmCartridgeAction(false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(btnWidth, 0))) {
            popups.pendingCartridgeAction = Control::PendingCartridgeAction::None;
            ImGui::CloseCurrentPopup();
        }
    });
}

void DrawBackendFrozenPopup(Control::PopupState& popups,
                            Control::RomCartridgeController& romCartridge,
                            float uiScale) {
    if (!popups.backendFrozen) {
        return;
    }

    constexpr const char* popupId = "Backend Frozen";
    if (!ImGui::IsPopupOpen(popupId)) {
        ImGui::OpenPopup(popupId);
    }

    DrawCenteredModal(popupId, kAutoResizeModalFlags, [&popups, &romCartridge, uiScale]() {
        DrawColoredText(Theme::Error, "The emulator backend has frozen.");
        ImGui::Spacing();
        ImGui::TextUnformatted("The emulator should be running, but no cycles have been emitted for 5 seconds.");
        ImGui::TextUnformatted("Do you want to restart the backend?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Restart Backend", ImVec2(140.0F * uiScale, 0.0F))) {
            popups.ResetWatchdog();
            romCartridge.ExecuteReset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Ignore", ImVec2(120.0F * uiScale, 0.0F))) {
            popups.ResetWatchdog();
            ImGui::CloseCurrentPopup();
        }
    });
}

}  // namespace

void DrawModals(ModalContext& ctx) {
    DrawROMAndStatePopups(ctx.backend, ctx.popups, ctx.uiScale);
    DrawSDCardPopups(ctx.popups, ctx.storage, ctx.uiScale);
    DrawCartridgePopups(ctx.backend, ctx.popups, ctx.romCartridge, ctx.uiScale);
    DrawBackendFrozenPopup(ctx.popups, ctx.romCartridge, ctx.uiScale);
    DrawBackendErrorPopup(ctx.backendError, ctx.lifecycle, ctx.cachedSidSampleRate, ctx.uiScale, ctx.requestExit);
    if (Frontend::Platform::SupportsSDKUpdates()) {
        DrawSDKUpdatePopup(ctx.sdk, ctx.emulation, ctx.crt);
    }
    DrawUpdatePopup(ctx.update, ctx.requestExit);
    DrawSDKBrowserPopup(ctx.sdk, ctx.romCartridge, ctx.uiScale);
}

}  // namespace GUI::PopupManager
