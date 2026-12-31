#include "Frontend/GUI/ConsoleWindow.h"

#include <imgui.h>

#include <array>
#include <cfloat>
#include <string>
#include <string_view>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformInput.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Console.h"

using namespace Control;
using namespace Core;

namespace GUI {

namespace {

void DrawLoadFileButton(const ROMState& rom, RomCartridgeController& romCartridge, bool cartLoaded) {
    const bool isLoaded = rom.loaded || cartLoaded;
    if (ImGui::Button(isLoaded ? "Eject File" : "Load File")) {
        if (isLoaded) {
            romCartridge.EjectCurrentRom();
        } else {
            Frontend::Platform::FileDialogRequest req{
                .key = "ChooseFileDlgKey",
                .title = "Choose File",
                .nativeFilters = "Supported Files (*.bin, *.65c){.bin,.65c,.c65},.bin,.65c,.*",
                .webAccept = ".bin,.65c,.c65",
                .defaultPath = ".",
            };
            Frontend::Platform::OpenFile(req, [&romCartridge](const Frontend::Platform::PickedFile& picked) {
                romCartridge.LoadRomOrCartridge(
                    picked.pathOrName, picked.bytes, /*showLoadedPopup=*/true, /*showErrorPopup=*/true);
            });
        }
    }
    ShowHoveredTooltip(cartLoaded ? "Eject currently loaded cartridge"
                                  : (rom.loaded ? "Eject currently loaded ROM"
                                                : "Open file dialog to load a 65C02 binary ROM (.bin) or Cartridge (.65c)"));
}

void DrawSDKButton(SDKState& sdk) {
    if (ImGui::Button("SDK ROMs")) {
        if (Frontend::Platform::SupportsLocalFilesystem()) {
            if (sdk.roms.empty() && sdk.midis.empty() && sdk.vrams.empty()) {
                SDKManager::ScanExtractedSDK(sdk);
            }
            sdk.showPopup = true;
        } else if (!sdk.loaded) {
            Frontend::Platform::FetchUrlFile(
                "roms/roms.json", "roms.json",
                [&sdk](const Frontend::Platform::PickedFile& picked) {
                    if (SDKManager::LoadWebCatalogJson(sdk, picked.bytes)) {
                        sdk.showPopup = true;
                    }
                });
        } else {
            sdk.showPopup = true;
        }
    }
    ShowHoveredTooltip("Browse pre-compiled SDK sample ROMs and demos");
}

void DrawIDEButton(const ROMState& rom, bool cartLoaded, const std::function<void()>& onOpenIDE) {
    ImGui::BeginDisabled(cartLoaded || rom.loaded);
    if (ImGui::Button("Open IDE")) {
        if (onOpenIDE) {
            onOpenIDE();
        }
    }
    ImGui::EndDisabled();
    ShowHoveredTooltip((cartLoaded || rom.loaded) ? "Eject cartridge/ROM first to use the IDE"
                                                  : "Open integrated C/Assembly code editor and compiler",
                       ImGuiHoveredFlags_AllowWhenDisabled);
}

float EstimateButtonWidth(const char* label) {
    return CalcButtonWidth(label);
}

struct WrappingRow {
    float availWidth = ImGui::GetContentRegionAvail().x;
    float spacingX = ImGui::GetStyle().ItemSpacing.x;
    float currentX = 0.0F;

    void PlaceNext(float itemWidth) {
        if (currentX > 0.0F && (currentX + spacingX + itemWidth) <= availWidth) {
            ImGui::SameLine();
            currentX += spacingX + itemWidth;
            return;
        }
        currentX = itemWidth;
    }
};

}  // namespace

void ConsolePanel::DrawButtonBar(Backend::IEmulatorBackend* backend,
                                 const ROMState& rom,
                                 SDKState& sdk,
                                 const RenderState& render,
                                 RomCartridgeController& romCartridge,
                                 const std::function<void()>& onOpenIDE,
                                 bool forceTouchControls) {
    const bool cartLoaded = backend != nullptr ? backend->GetCartridge().loaded : false;
    const char* loadLabel = (rom.loaded || cartLoaded) ? "Eject File" : "Load File";
    WrappingRow row;

    row.PlaceNext(EstimateButtonWidth(loadLabel));
    DrawLoadFileButton(rom, romCartridge, cartLoaded);

    row.PlaceNext(EstimateButtonWidth("SDK ROMs"));
    DrawSDKButton(sdk);

    row.PlaceNext(EstimateButtonWidth("Copy Output"));
    if (ImGui::Button("Copy Output")) {
        ImGui::OpenPopup("CopyConsoleOutput");
    }
    ShowHoveredTooltip("Copy console terminal text to clipboard");

    row.PlaceNext(EstimateButtonWidth("Paste"));
    if (ImGui::Button("Paste")) {
        PasteClipboardToBackend(backend);
    }
    ShowHoveredTooltip("Paste text from clipboard (Ctrl+V)");

    if (Frontend::Platform::SupportsIDE()) {
        row.PlaceNext(EstimateButtonWidth("Open IDE"));
        DrawIDEButton(rom, cartLoaded, onOpenIDE);
    }

    const bool showTouchControls = Frontend::Platform::IsTouchDevice() || forceTouchControls;
    if (showTouchControls) {
        row.PlaceNext(EstimateButtonWidth("Keyboard"));
        if (ImGui::Button("Keyboard")) {
            Frontend::Platform::ShowSoftKeyboard();
            ImGui::SetWindowFocus("Console");
        }
    }

    if (showTouchControls) {
        struct QuickKey {
            const char* label;
            std::string_view seq;
        };
        static constexpr std::array<QuickKey, 8> quickKeys = {{
            {"Esc", "\x1B"},
            {"Tab", "\x09"},
            {"Ctrl+C", "\x03"},
            {"Up", "\x1B[A"},
            {"Down", "\x1B[B"},
            {"Left", "\x1B[D"},
            {"Right", "\x1B[C"},
            {"Enter", "\r"},
        }};

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                            ImVec2(4.0F * render.uiScale, 4.0F * render.uiScale));
        WrappingRow quickRow;
        for (const auto& qk : quickKeys) {
            quickRow.PlaceNext(EstimateButtonWidth(qk.label));
            if (ImGui::Button(qk.label) && backend != nullptr) {
                if (qk.seq.size() == 1) {
                    backend->InjectKey(qk.seq[0]);
                } else {
                    backend->InjectText(qk.seq);
                }
            }
        }
        ImGui::PopStyleVar();
    }

    ImGui::Separator();
}

void ConsolePanel::DrawCopyOutputModal(float uiScale) {
    const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(displaySize.x * 0.75F, displaySize.y * 0.75F), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5F, displaySize.y * 0.5F), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("CopyConsoleOutput", nullptr, ImGuiWindowFlags_NoResize)) {
        if (ImGui::IsWindowAppearing()) {
            viewState_.copyBuffer.clear();
            for (const auto& line : Console::GetLines()) {
                viewState_.copyBuffer += line;
                viewState_.copyBuffer += "\n";
            }
            viewState_.copyBuffer += Console::GetCurrentLine();
        }

        const float buttonRowHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
        ImGui::InputTextMultiline("##CopySource", viewState_.copyBuffer.data(), viewState_.copyBuffer.size() + 1,
                                  ImVec2(-FLT_MIN, ImGui::GetContentRegionAvail().y - buttonRowHeight),
                                  ImGuiInputTextFlags_ReadOnly);

        if (ImGui::Button("Copy to Clipboard", ImVec2(160.0F * uiScale, 0))) {
            Frontend::Platform::SetClipboardText(viewState_.copyBuffer);
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(120.0F * uiScale, 0))) {
            viewState_.copyBuffer.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void ConsolePanel::Draw(Backend::IEmulatorBackend* backend,
                        const ROMState& rom,
                        SDKState& sdk,
                        const RenderState& render,
                        RomCartridgeController& romCartridge,
                        const std::function<void()>& onOpenIDE,
                        const WindowSlot& slot) {
    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::Begin("Console", nullptr, slot.flags);

    DrawButtonBar(backend, rom, sdk, render, romCartridge, onOpenIDE, slot.showTouchControls);
    DrawConsoleView(backend, render.uiScale, viewState_);
    DrawCopyOutputModal(render.uiScale);

    ImGui::End();
}

}  // namespace GUI
