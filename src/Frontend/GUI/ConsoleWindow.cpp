#include "Frontend/GUI/ConsoleWindow.h"
#include "Frontend/GUI/ConsoleView.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/GUI/SDKBrowserPopup.h"
#include "Frontend/Control/RomCartridgeLoaderService.h"
#include "Frontend/Control/CartridgeUtils.h"
#include "Frontend/Platform/PlatformUtils.h"

#include "Frontend/GUI/CustomFileDialog.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Core/Console.h"
#include "Hardware/Core/Logger.h"

using namespace Control;
using namespace Core;
using namespace Hardware;

#ifdef TARGET_WASM
#include "Frontend/web/WebFileUtils.h"
#include <nlohmann/json.hpp>
#else
#include "Frontend/Control/SDKManager.h"
#endif

namespace GUI {

static void DrawLoadFileButton(AppState& state, bool cartLoaded) {
    const bool isLoaded = state.rom.loaded || cartLoaded;
    if (ImGui::Button(isLoaded ? "Eject File" : "Load File")) {
        if (isLoaded) {
            if (cartLoaded) {
                Control::PromptOrExecuteCartridgeAction(state, Control::PendingCartridgeAction::Eject);
            } else {
                state.rom.loaded = false;
                state.rom.bin = "";
                if (state.backend) {
                    state.backend->Reset();
                    state.backend->Pause();
                }
                if (state.crtFilter.IsInitialized()) {
                    state.crtFilter.Reset();
                }
                state.render.lastDisplayTex = 0;
            }
        } else {
#ifdef TARGET_WASM
            WebFileUtils::onFilePickedCallback = [&state](const char* filename, const uint8_t* data, int size) {
                std::vector<uint8_t> dataVec(data, data + size);
                std::string_view nameView(filename);
                if (nameView.ends_with(".65c") || nameView.ends_with(".c65")) {
                    // Defer JS file drop handling to main loop (outside ImGui frame)
                    state.popups.showCartridgeLoaded = Control::LoadCartridge(state, filename, dataVec);
                } else {
                    if (!Control::LoadBinaryRom(state, filename, dataVec)) {
                        Core::Logger::Error("Failed to load ROM");
                    }
                }
            };
            WebFileUtils::open_browser_file_picker(".bin,.65c,.c65");
#else
            if (!Frontend::CustomFileDialog::IsOpened()) {
                Frontend::CustomFileDialog::OpenDialog("ChooseFileDlgKey", "Choose File", "Supported Files (*.bin, *.65c){.bin,.65c,.c65},.bin,.65c,.*", ".");
            }
#endif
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

static void DrawSDKButton(AppState& state) {
    if (ImGui::Button("SDK ROMs")) {
#ifdef TARGET_WASM
        if (!state.sdk.loaded) {
            WebFileUtils::onFilePickedCallback = [&state](const char* filename, const uint8_t* data, int size) {
                try {
                    auto j = nlohmann::json::parse(std::string(std::bit_cast<const char*>(data), size));
                    state.sdk.roms = j.at("roms").get<std::vector<std::string>>();
                    state.sdk.midis = j.at("midis").get<std::vector<std::string>>();
                    state.sdk.vrams = j.at("vrams").get<std::vector<std::string>>();
                    state.sdk.loaded = true;
                    state.sdk.showPopup = true;
                } catch (...) {
                    Core::Logger::Error("Failed to parse roms.json");
                }
            };
            WebFileUtils::fetch_file("roms/roms.json", "roms.json");
        } else {
            state.sdk.showPopup = true;
        }
#else
        if (state.sdk.roms.empty() && state.sdk.midis.empty() && state.sdk.vrams.empty()) {
            SDKManager::ScanExtractedSDK(state);
        }
        state.sdk.showPopup = true;
#endif
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Browse pre-compiled SDK sample ROMs and demos");
        ImGui::EndTooltip();
    }
}

#ifndef TARGET_WASM
static void DrawIDEButton(AppState& state, bool cartLoaded) {
    ImGui::BeginDisabled(cartLoaded || state.rom.loaded);
    if (ImGui::Button("Open IDE")) {
        state.ide.open = !state.ide.open;
        if (state.ide.code.empty()) {
            state.ide.code = "// Write your C or Assembly here!\n";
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
#endif

static float EstimateButtonWidth(const char* label) {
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

static void DrawConsoleButtonBar(AppState& state, bool forceTouchControls) {
    const bool cartLoaded = state.backend ? state.backend->GetCartridge().loaded : false;
    const char* loadLabel = (state.rom.loaded || cartLoaded) ? "Eject File" : "Load File";
    WrappingRow row;

    row.PlaceNext(EstimateButtonWidth(loadLabel));
    DrawLoadFileButton(state, cartLoaded);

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
        const char* clip = ImGui::GetClipboardText();
        if (clip != nullptr && clip[0] != '\0' && state.backend) {
            state.backend->InjectText(clip);
        }
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Paste text from clipboard (Ctrl+V)");
        ImGui::EndTooltip();
    }

#ifndef TARGET_WASM
    row.PlaceNext(EstimateButtonWidth("Open IDE"));
    DrawIDEButton(state, cartLoaded);
#endif

    const bool showTouchControls = Frontend::Platform::IsTouchDevice() || forceTouchControls;
    if (showTouchControls) {
        row.PlaceNext(EstimateButtonWidth("Keyboard"));
        if (ImGui::Button("Keyboard")) {
            Frontend::Platform::ShowSoftKeyboard();
            ImGui::SetWindowFocus("Console");
        }
    }

    DrawSDKBrowserPopup(state);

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

static void DrawCopyOutputModal(AppState& state) {
    const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(displaySize.x * 0.75F, displaySize.y * 0.75F), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(displaySize.x * 0.5F, displaySize.y * 0.5F), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("CopyConsoleOutput", nullptr, ImGuiWindowFlags_NoResize)) {
        static std::string fullText;
        if (ImGui::IsWindowAppearing()) {
            fullText.clear();
            for (const auto& line : Console::GetLines()) {
                fullText += line;
                fullText += "\n";
            }
            fullText += Console::GetCurrentLine();
        }

        const float buttonRowHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
        ImGui::InputTextMultiline("##CopySource", fullText.data(), fullText.size() + 1,
                                  ImVec2(-FLT_MIN, ImGui::GetContentRegionAvail().y - buttonRowHeight),
                                  ImGuiInputTextFlags_ReadOnly);

        if (ImGui::Button("Close", ImVec2(120.0F * state.render.uiScale, 0))) {
            fullText.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawConsoleWindow(Control::AppState& state, const GUI::WindowSlot& slot) {
    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::Begin("Console", nullptr, slot.flags);

    DrawConsoleButtonBar(state, slot.showTouchControls);
    DrawConsoleView(state);
    DrawCopyOutputModal(state);

    ImGui::End();
}

}  // namespace GUI
