#include "Frontend/GUI/PopupManager.h"

#include <imgui.h>
#include <format>
#include <string>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SessionController.h"
#include "Hardware/Core/Emulator/SavestateManager.h"

namespace GUI::PopupManager {

namespace {

void DrawROMAndStatePopups(Control::AppState& state) {
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    if (state.popups.showErrorLoadingRom &&
        (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("ErrorLoadingROM"))) {
        ImGui::OpenPopup("ErrorLoadingROM");
        state.popups.showErrorLoadingRom = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("ErrorLoadingROM", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextUnformatted("Error loading ROM. Please check the file.");
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (state.popups.showErrorSavingState &&
        (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("ErrorSavingState"))) {
        ImGui::OpenPopup("ErrorSavingState");
        state.popups.showErrorSavingState = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("ErrorSavingState", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextUnformatted("Error saving state. Please check your permissions.");
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (state.popups.showSavestateFeedback &&
        (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("SavestateFeedback"))) {
        ImGui::OpenPopup("SavestateFeedback");
        state.popups.showSavestateFeedback = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("SavestateFeedback", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        auto result = state.backend ? state.backend->GetLastLoadResult() : Core::SavestateLoadResult::GenericError;
        if (result == Core::SavestateLoadResult::VersionMismatch || result == Core::SavestateLoadResult::HashMismatch) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 1.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("Warning: Savestate compatibility issue");
            ImGui::PopStyleColor();
            if (result == Core::SavestateLoadResult::VersionMismatch) {
                ImGui::TextUnformatted("Version mismatch detected:");
                ImGui::Bullet();
                std::string savedVer = state.backend ? state.backend->GetLastLoadVersion() : "unknown";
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
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("Error: Failed to load state");
            ImGui::PopStyleColor();
            ImGui::TextUnformatted("The data is structurally incompatible or corrupted.");
        } else {
            ImGui::TextUnformatted("An unknown error occurred while loading the state.");
        }

        ImGui::Spacing();
        ImGui::SetNextWindowSize(ImVec2(120.0F * state.render.uiScale, 0));
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawSDCardPopups(Control::AppState& state, Control::SessionController& session) {
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    if (state.popups.sdCardDisabled && (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("SD Card Disabled"))) {
        ImGui::OpenPopup("SD Card Disabled");
        state.popups.sdCardDisabled = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("SD Card Disabled", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextUnformatted("The SD Card device is currently disabled in the Memory Layout.");
        ImGui::TextUnformatted("Please enable it in the Memory Layout (Debugger -> Memory Layout) to use it.");
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (state.popups.sdCardWebWarning && (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("SD Card Web Warning"))) {
        ImGui::OpenPopup("SD Card Web Warning");
        state.popups.sdCardWebWarning = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("SD Card Web Warning", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextUnformatted("SD Card Mounted (Web Port)");
        ImGui::Separator();
        ImGui::TextUnformatted("Due to browser security limitations, changes made to the SD card");
        ImGui::TextUnformatted("are stored in a virtual filesystem and NOT synced to your local file.");
        ImGui::Spacing();
        ImGui::TextUnformatted("To save your changes, you MUST use 'Unmount & Save (Download)'");
        ImGui::TextUnformatted("or the 'Save Changes' button in the Control Window.");
        ImGui::Spacing();
        if (ImGui::Button("I Understand", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (state.popups.sdCardMountSentinelWarning && (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("SD Folder Deletion Warning"))) {
        ImGui::OpenPopup("SD Folder Deletion Warning");
        state.popups.sdCardMountSentinelWarning = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("SD Folder Deletion Warning", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextUnformatted("The sentinel file '.65C02_SIM_mount' was not found in:");
        ImGui::TextUnformatted(state.popups.sdCardPendingMountFolder.c_str());
        ImGui::Spacing();
        ImGui::TextUnformatted("Without this file, file deletions on the host will be restricted to prevent accidental data loss.");
        ImGui::Spacing();
        if (ImGui::Button("Create .65C02_SIM_mount & Allow Deletion")) {
            session.ConfirmMountFolder(true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Mount with Deletions Restricted")) {
            session.ConfirmMountFolder(false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            state.popups.sdCardPendingMountFolder.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawCartridgePopups(Control::AppState& state, Control::SessionController& session) {
    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    if (state.popups.showCartridgeLoaded && (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("Cartridge Loaded"))) {
        ImGui::OpenPopup("Cartridge Loaded");
        state.popups.showCartridgeLoaded = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));

    if (ImGui::BeginPopupModal("Cartridge Loaded", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        if (state.backend && state.backend->GetCartridge().loaded) {
            const auto& cart = state.backend->GetCartridge();
            std::string nameLine = "Name: " + cart.metadata.name;
            std::string authorLine = "Author: " + cart.metadata.author;
            std::string versionLine = "Version: " + cart.metadata.version;
            ImGui::TextUnformatted(nameLine.c_str());
            ImGui::TextUnformatted(authorLine.c_str());
            ImGui::TextUnformatted(versionLine.c_str());
            ImGui::Separator();
            ImGui::TextUnformatted(cart.metadata.description.c_str());
        }
        ImGui::Separator();
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (state.popups.showCartridgeSavePrompt && (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen("Save SD Card Changes?###CartridgeSDSavePrompt"))) {
        ImGui::OpenPopup("Save SD Card Changes?###CartridgeSDSavePrompt");
        state.popups.showCartridgeSavePrompt = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("Save SD Card Changes?###CartridgeSDSavePrompt", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextUnformatted("The SD card data in the cartridge has been modified.");
        ImGui::TextUnformatted("Do you want to save changes back to the cartridge (.65c)?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float availWidth = ImGui::GetContentRegionAvail().x;
        float spacing = ImGui::GetStyle().ItemSpacing.x;
        float btnWidth = (availWidth - spacing * 2.0F) / 3.0F;

        if (ImGui::Button("Save", ImVec2(btnWidth, 0))) {
            session.ConfirmCartridgeAction(true);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't Save", ImVec2(btnWidth, 0))) {
            session.ConfirmCartridgeAction(false);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(btnWidth, 0))) {
            state.popups.pendingCartridgeAction = Control::PendingCartridgeAction::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawBackendFrozenPopup(Control::AppState& state, Control::SessionController& session) {
    if (!state.popups.backendFrozen) {
        return;
    }

    constexpr const char* popupId = "Backend Frozen";
    if (!ImGui::IsPopupOpen(popupId)) {
        ImGui::OpenPopup(popupId);
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));

    if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextColored(ImVec4(1.0F, 0.3F, 0.3F, 1.0F), "The emulator backend has frozen.");
        ImGui::Spacing();
        ImGui::TextUnformatted("The emulator should be running, but no cycles have been emitted for 5 seconds.");
        ImGui::TextUnformatted("Do you want to restart the backend?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Restart Backend", ImVec2(140.0F * state.render.uiScale, 0.0F))) {
            state.popups.ResetWatchdog();
            session.ExecuteReset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Ignore", ImVec2(120.0F * state.render.uiScale, 0.0F))) {
            state.popups.ResetWatchdog();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}

}  // namespace

void Draw(Control::AppState& state, Control::SessionController& session) {
    DrawROMAndStatePopups(state);
    DrawSDCardPopups(state, session);
    DrawCartridgePopups(state, session);
    DrawBackendFrozenPopup(state, session);
}

}  // namespace GUI::PopupManager
