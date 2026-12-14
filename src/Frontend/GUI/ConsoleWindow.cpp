#include "Frontend/GUI/ConsoleWindow.h"

#include <imgui.h>

#include <array>
#include <bit>
#include <cfloat>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/GUI/SDKBrowserPopup.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Console.h"
#include "Hardware/Core/Logger.h"

using namespace Control;
using namespace Core;

namespace GUI {

namespace {

void DrawLoadFileButton(AppState& state, SessionController& session, bool cartLoaded) {
    const bool isLoaded = state.rom.loaded || cartLoaded;
    if (ImGui::Button(isLoaded ? "Eject File" : "Load File")) {
        if (isLoaded) {
            session.EjectCurrentRom();
        } else {
            Frontend::Platform::FileDialogRequest req{
                .key = "ChooseFileDlgKey",
                .title = "Choose File",
                .nativeFilters = "Supported Files (*.bin, *.65c){.bin,.65c,.c65},.bin,.65c,.*",
                .webAccept = ".bin,.65c,.c65",
                .defaultPath = ".",
            };
            Frontend::Platform::OpenFile(req, [&session](const Frontend::Platform::PickedFile& picked) {
                session.LoadRomOrCartridge(
                    picked.pathOrName, picked.bytes, /*showLoadedPopup=*/true, /*showErrorPopup=*/true);
            });
        }
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        if (cartLoaded) {
            ImGui::TextUnformatted("Eject currently loaded cartridge");
        } else if (state.rom.loaded) {
            ImGui::TextUnformatted("Eject currently loaded ROM");
        } else {
            ImGui::TextUnformatted("Open file dialog to load a 65C02 binary ROM (.bin) or Cartridge (.65c)");
        }
        ImGui::EndTooltip();
    }
}

void DrawSDKButton(AppState& state) {
    if (ImGui::Button("SDK ROMs")) {
        if (Frontend::Platform::SupportsLocalFilesystem()) {
            if (state.sdk.roms.empty() && state.sdk.midis.empty() && state.sdk.vrams.empty()) {
                SDKManager::ScanExtractedSDK(state);
            }
            state.sdk.showPopup = true;
        } else if (!state.sdk.loaded) {
            Frontend::Platform::FetchUrlFile(
                "roms/roms.json", "roms.json",
                [&state](const Frontend::Platform::PickedFile& picked) {
                    try {
                        const std::string jsonStr(
                            std::bit_cast<const char*>(picked.bytes.data()), picked.bytes.size());
                        auto j = nlohmann::json::parse(jsonStr);
                        state.sdk.roms = j.at("roms").get<std::vector<std::string>>();
                        state.sdk.midis = j.at("midis").get<std::vector<std::string>>();
                        state.sdk.vrams = j.at("vrams").get<std::vector<std::string>>();
                        state.sdk.loaded = true;
                        state.sdk.showPopup = true;
                    } catch (...) {
                        Core::Logger::Error("Failed to parse roms.json");
                    }
                });
        } else {
            state.sdk.showPopup = true;
        }
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Browse pre-compiled SDK sample ROMs and demos");
        ImGui::EndTooltip();
    }
}

void DrawIDEButton(const AppState& state, bool cartLoaded, const std::function<void()>& onOpenIDE) {
    ImGui::BeginDisabled(cartLoaded || state.rom.loaded);
    if (ImGui::Button("Open IDE")) {
        if (onOpenIDE) {
            onOpenIDE();
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (cartLoaded || state.rom.loaded) {
            ImGui::TextUnformatted("Eject cartridge/ROM first to use the IDE");
        } else {
            ImGui::TextUnformatted("Open integrated C/Assembly code editor and compiler");
        }
        ImGui::EndTooltip();
    }
}

float EstimateButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0F;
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

void ConsolePanel::DrawButtonBar(AppState& state,
                                 SessionController& session,
                                 const std::function<void()>& onOpenIDE,
                                 bool forceTouchControls) {
    const bool cartLoaded = state.backend ? state.backend->GetCartridge().loaded : false;
    const char* loadLabel = (state.rom.loaded || cartLoaded) ? "Eject File" : "Load File";
    WrappingRow row;

    row.PlaceNext(EstimateButtonWidth(loadLabel));
    DrawLoadFileButton(state, session, cartLoaded);

    row.PlaceNext(EstimateButtonWidth("SDK ROMs"));
    DrawSDKButton(state);

    row.PlaceNext(EstimateButtonWidth("Copy Output"));
    if (ImGui::Button("Copy Output")) {
        ImGui::OpenPopup("CopyConsoleOutput");
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Copy console terminal text to clipboard");
        ImGui::EndTooltip();
    }

    row.PlaceNext(EstimateButtonWidth("Paste"));
    if (ImGui::Button("Paste")) {
        PasteClipboardToBackend(state);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Paste text from clipboard (Ctrl+V)");
        ImGui::EndTooltip();
    }

    if (Frontend::Platform::SupportsIDE()) {
        row.PlaceNext(EstimateButtonWidth("Open IDE"));
        DrawIDEButton(state, cartLoaded, onOpenIDE);
    }

    const bool showTouchControls = Frontend::Platform::IsTouchDevice() || forceTouchControls;
    if (showTouchControls) {
        row.PlaceNext(EstimateButtonWidth("Keyboard"));
        if (ImGui::Button("Keyboard")) {
            Frontend::Platform::ShowSoftKeyboard();
            ImGui::SetWindowFocus("Console");
        }
    }

    DrawSDKBrowserPopup(state, session);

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
                            ImVec2(4.0F * state.render.uiScale, 4.0F * state.render.uiScale));
        WrappingRow quickRow;
        for (const auto& qk : quickKeys) {
            quickRow.PlaceNext(EstimateButtonWidth(qk.label));
            if (ImGui::Button(qk.label) && state.backend != nullptr) {
                if (qk.seq.size() == 1) {
                    state.backend->InjectKey(qk.seq[0]);
                } else {
                    state.backend->InjectText(qk.seq);
                }
            }
        }
        ImGui::PopStyleVar();
    }

    ImGui::Separator();
}

void ConsolePanel::DrawCopyOutputModal(const AppState& state) {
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

        if (ImGui::Button("Close", ImVec2(120.0F * state.render.uiScale, 0))) {
            viewState_.copyBuffer.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void ConsolePanel::Draw(AppState& state,
                        SessionController& session,
                        const std::function<void()>& onOpenIDE,
                        const WindowSlot& slot) {
    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::Begin("Console", nullptr, slot.flags);

    DrawButtonBar(state, session, onOpenIDE, slot.showTouchControls);
    DrawConsoleView(state, viewState_);
    DrawCopyOutputModal(state);

    ImGui::End();
}

}  // namespace GUI
