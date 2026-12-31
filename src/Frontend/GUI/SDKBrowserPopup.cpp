#include "Frontend/GUI/SDKBrowserPopup.h"

#include <imgui.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Hardware/Core/Logger.h"

namespace GUI {

namespace {

void DrawSDKColumn(Control::RomCartridgeController& romCartridge,
                   const std::vector<std::string>& files,
                   const std::string& subfolder) {
    for (const auto& file : files) {
        std::string displayName = file;
        const std::filesystem::path filePath(file);
        if (Frontend::IsCartridgeExtension(filePath.extension().string())) {
            displayName = filePath.stem().string();
        }
        const std::string label = displayName + "##" + file;
        if (ImGui::Selectable(label.c_str())) {
            if (Frontend::Platform::SupportsLocalFilesystem()) {
                const std::string path = (Control::SDKInstaller::GetSDKDir() / subfolder / file).string();
                if (!romCartridge.LoadRomOrCartridge(path, {}, /*showLoadedPopup=*/true, /*showErrorPopup=*/true)) {
                    Core::Logger::Error("SDK: Failed to load SDK cartridge {}", file);
                }
            } else {
                std::string url = "roms/";
                if (subfolder != "cartridge") {
                    url += subfolder;
                    url += "/";
                }
                url += file;
                Frontend::Platform::FetchUrlFile(
                    url, file,
                    [&romCartridge](const Frontend::Platform::PickedFile& picked) {
                        romCartridge.LoadRomOrCartridge(
                            picked.pathOrName, picked.bytes, /*showLoadedPopup=*/true, /*showErrorPopup=*/true);
                    });
            }
            ImGui::CloseCurrentPopup();
        }
    }
}

}  // namespace

void DrawSDKBrowserPopup(Control::SDKState& sdk, Control::RomCartridgeController& romCartridge, float uiScale) {
    if (sdk.showPopup) {
        ImGui::OpenPopup("SDK ROMs");
        sdk.showPopup = false;
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float verticalPadding = 40.0F * uiScale;
    const float popupHeight = std::max(200.0F * uiScale, viewport->WorkSize.y - (verticalPadding * 2.0F));
    const float popupWidth = std::min(800.0F * uiScale, viewport->WorkSize.x - (40.0F * uiScale));

    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5F, 0.5F));
    ImGui::SetNextWindowSize(ImVec2(popupWidth, popupHeight), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal("SDK ROMs", nullptr, ImGuiWindowFlags_None)) {
        const float footerHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
        bool canScrollDown = false;

        if (ImGui::BeginChild("SDKListRegion", ImVec2(0, -footerHeight), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
            if (sdk.roms.empty() && sdk.midis.empty() && sdk.vrams.empty()) {
                if (Frontend::Platform::SupportsLocalFilesystem()) {
                    ImGui::TextUnformatted("No SDK resources found in 'SDK/' directory.");
                    ImGui::TextUnformatted("Ensure SDK.zip was present at build time.");
                } else {
                    ImGui::TextUnformatted("Loading ROM list...");
                }
            } else {
                ImGui::Columns(3, "SDKColumns", true);
                ImGui::Separator();
                ImGui::TextUnformatted("ROMs");
                ImGui::NextColumn();
                ImGui::TextUnformatted("MIDIs");
                ImGui::NextColumn();
                ImGui::TextUnformatted("VRAMs");
                ImGui::NextColumn();
                ImGui::Separator();

                DrawSDKColumn(romCartridge, sdk.roms, "cartridge");
                ImGui::NextColumn();
                DrawSDKColumn(romCartridge, sdk.midis, "midi");
                ImGui::NextColumn();
                DrawSDKColumn(romCartridge, sdk.vrams, "vram");
                ImGui::NextColumn();

                ImGui::Columns(1);
            }
            canScrollDown = ImGui::GetScrollY() < ImGui::GetScrollMaxY();
        }
        ImGui::EndChild();

        ImGui::Separator();
        if (ImGui::Button("Close", ImVec2(std::max(120.0F * uiScale, CalcButtonWidth("Close")), 0.0F))) {
            ImGui::CloseCurrentPopup();
        }
        if (canScrollDown) {
            ImGui::SameLine();
            ImGui::TextDisabled("▼ Scroll down for more");
        }
        ImGui::EndPopup();
    }
}

}  // namespace GUI
