#include "Frontend/GUI/Debugger/SettingsWindow.h"

#include "Frontend/GUI/CustomFileDialog.h"
#include <SDL3/SDL.h>
#include <imgui.h>

#include <array>
#include <chrono>
#include <ctime>
#include <format>
#include <iterator>
#include <sstream>
#include <utility>
#include <vector>
#include <filesystem>
#include "Frontend/Control/CartridgeExporter.h"
#include <nlohmann/json.hpp>
#include "Hardware/Core/Logger.h"

#include "Frontend/Control/SDUtils.h"
#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/ConfigPlatform.h"
#ifdef TARGET_WASM
#include <fstream>
#include "Frontend/web/WebFileUtils.h"
#endif

using namespace Control;
using namespace Core;
using namespace Hardware;

namespace GUI {

template <typename Fn>
static void MutateSDCardSafely(Backend::IEmulatorBackend& backend, Fn&& fn) {
    const bool wasRunning = backend.IsRunning() && !backend.IsPaused();
    backend.WaitUntilSafeToMutate();
    std::forward<Fn>(fn)(backend.GetSDCard());
    if (wasRunning) {
        backend.Resume();
    }
}

static void DrawEmulationSettings(AppState& state) {
    ImGui::SeparatorText("Emulation");
    bool cycleOverridden = state.backend->GetCartridge().config.cycleAccurate.has_value();
    ImGui::BeginDisabled(cycleOverridden);
    if (ImGui::Checkbox("Cycle-Accurate", &state.emulation.cycleAccurate)) {
        state.backend->SetCycleAccurate(state.emulation.cycleAccurate);
    }
    ImGui::EndDisabled();
    if (cycleOverridden && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (ImGui::BeginItemTooltip()) {
            ImGui::TextUnformatted("Managed by Cartridge");
            ImGui::EndTooltip();
        }
    }

    ImGui::Checkbox("Force load savestate", &state.emulation.forceLoadSaveState);
#ifdef TARGET_WASM
    bool dummyAutoReload = false;
    ImGui::BeginDisabled(true);
    ImGui::Checkbox("Auto-Reload Bin", &dummyAutoReload);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (ImGui::BeginItemTooltip()) {
            ImGui::TextUnformatted("Auto-reload is not supported in the web build.");
            ImGui::EndTooltip();
        }
    }
#else
    if (ImGui::Checkbox("Auto-Reload Bin", &state.emulation.autoReload)) {
        state.backend->SetAutoReload(state.emulation.autoReload);
    }
#endif
    if (ImGui::Checkbox("Random SD Read Latency", &state.emulation.sdLatencyEnabled)) {
        MutateSDCardSafely(*state.backend, [&](SDCard& sd) {
            sd.SetReadLatencyEnabled(state.emulation.sdLatencyEnabled);
        });
    }
    if (ImGui::Checkbox("Random RAM at Power-On", &state.emulation.ramPowerOnPattern)) {
        state.backend->GetRAM().SetPowerOnPattern(state.emulation.ramPowerOnPattern);
    }
    ImGui::SetItemTooltip("Fills RAM with random bytes on next Reset to catch uninitialized variables.");
    ImGui::Checkbox("Phase Trigger (Wave Stabilization)", &state.emulation.sidPhaseTrigger);
    ImGui::SetItemTooltip("Locks voice preview waveform to phase reset/zero-crossing to keep waves static for observing Pulse Width (PW) changes.");
    ImGui::Checkbox("SID ADSR Bug Warning", &state.emulation.sidADSRWarning);
    ImGui::SetItemTooltip("Displays a warning indicator in the SID Viewer when rapid Gate transitions cause an ADSR delay bug.");
    ImGui::Checkbox("VRAM Pixel Inspector", &state.emulation.vramPixelInspector);
    ImGui::SetItemTooltip("Enables tooltip inspection and pixel locking on click in the VRAM Viewer.");
}

static void DrawScriptingSettings(AppState& state) {
    ImGui::SeparatorText("Scripting");

    if (state.script.loaded) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
        ImGui::TextUnformatted("Script Loaded & Running");
        ImGui::PopStyleColor();
        if (ImGui::Button("Stop Script", ImVec2(-FLT_MIN, 0))) {
            state.backend->GetScriptEngine().Stop();
            state.script.loaded = false;
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.0F, 0.0F, 1.0F));
        ImGui::TextUnformatted("No Script Loaded");
        ImGui::PopStyleColor();
#ifdef TARGET_WASM
        ImGui::BeginDisabled();
        if (ImGui::Button("Load & Run Script (.s65)", ImVec2(-FLT_MIN, 0))) {
            WebFileUtils::onFilePickedCallback = [&state](const char* filename, const uint8_t* data, int size) {
                std::string virtualPath = "/tmp/" + std::string(filename);
                FILE* f = fopen(virtualPath.c_str(), "wb");
                if (f) {
                    fwrite(data, 1, size, f);
                    fclose(f);
                }

                state.script.path = virtualPath;
                state.script.loaded = true;
                state.script.showConsole = true;
                state.backend->Pause();
                state.backend->GetScriptEngine().LoadAndRun(virtualPath);
            };
            WebFileUtils::open_browser_file_picker(".s65");
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            if (ImGui::BeginItemTooltip()) {
                ImGui::TextUnformatted("S65 scripting is not supported in the web build yet.");
                ImGui::EndTooltip();
            }
        }
#else
        if (ImGui::Button("Load & Run Script (.s65)", ImVec2(-FLT_MIN, 0))) {
            Frontend::CustomFileDialog::OpenDialog("LoadScriptDlgKey", "Load S65 Script", ".s65", ".", "", 1, nullptr,
                                                    ImGuiFileDialogFlags_None);
        }
#endif
    }
}

static void DrawSDCardSettings(AppState& state) {
    ImGui::SeparatorText("Storage (SD Card)");

    bool cartridgeHasSD = !state.backend->GetCartridge().sdCardPath.empty();
    bool sdMounted = state.backend->GetSDCard().IsMounted();
    if (sdMounted) {
        if (state.backend->GetSDCard().IsFolderMount()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("SD Host Folder Mounted");
            ImGui::PopStyleColor();
            ImGui::Text("Path: %s", state.backend->GetSDCard().GetMountedPath().c_str());
            if (state.backend->GetSDCard().IsDeletionAllowed()) {
                ImGui::TextUnformatted("Host Deletions: Allowed");
            } else {
                ImGui::TextUnformatted("Host Deletions: Restricted");
            }
            if (ImGui::Button("Sync Folder", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
                MutateSDCardSafely(*state.backend, [](SDCard& sd) { sd.SyncFromHost(); });
            }
            ImGui::SameLine();
            if (ImGui::Button("Unmount SD Card", ImVec2(-FLT_MIN, 0))) {
                MutateSDCardSafely(*state.backend, [](SDCard& sd) { sd.Unmount(); });
            }
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("SD Card Mounted");
            ImGui::PopStyleColor();
#ifdef TARGET_WASM
            if (ImGui::Button("Save Changes", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
                std::string path = state.backend->GetSDCard().GetMountedPath();
                if (!path.empty()) {
                    std::ifstream ifs(path, std::ios::binary);
                    if (ifs.is_open()) {
                        std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
                        std::string filename = std::filesystem::path(path).filename().string();
                        WebFileUtils::download_file(filename.c_str(), buffer.data(), buffer.size());
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Unmount", ImVec2(-FLT_MIN, 0))) {
                MutateSDCardSafely(*state.backend, [](SDCard& sd) { sd.Unmount(); });
            }
#else
            if (ImGui::Button("Unmount SD Card", ImVec2(-FLT_MIN, 0))) {
                MutateSDCardSafely(*state.backend, [](SDCard& sd) { sd.Unmount(); });
            }
#endif
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.0F, 0.0F, 1.0F));
        ImGui::TextUnformatted("SD Card Not Mounted");
        ImGui::PopStyleColor();
        ImGui::BeginDisabled(cartridgeHasSD);
#ifdef TARGET_WASM
        if (ImGui::Button("Create New", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
            std::string tempPath = "/tmp/new_sd.img";
            if (GUI::CreateFAT16Image(tempPath)) {
                std::ifstream ifs(tempPath, std::ios::binary);
                std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
                WebFileUtils::download_file("new_sd.img", buffer.data(), buffer.size());
                
                if (GUI::IsSDCardEnabled(state)) {
                    MutateSDCardSafely(*state.backend, [&](SDCard& sd) { sd.Mount(tempPath); });
                    state.popups.sdCardWebWarning = true;
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Mount IMG", ImVec2(-FLT_MIN, 0))) {
            WebFileUtils::onFilePickedCallback = [&state](const char* filename, const uint8_t* data, int size) {
                std::string virtualPath = "/tmp/" + std::string(filename);
                FILE* f = fopen(virtualPath.c_str(), "wb");
                if (f) {
                    fwrite(data, 1, size, f);
                    fclose(f);
                }

                if (GUI::IsSDCardEnabled(state)) {
                    MutateSDCardSafely(*state.backend, [&](SDCard& sd) { sd.Mount(virtualPath); });
                    state.popups.sdCardWebWarning = true;
                } else {
                    state.popups.sdCardDisabled = true;
                }
            };
            WebFileUtils::open_browser_file_picker(".img");
        }
#else
        if (ImGui::Button("Create New", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
            Frontend::CustomFileDialog::OpenDialog("CreateSDDlgKey", "Save New SD Image", ".img", ".", "", 1, nullptr,
                                                    ImGuiFileDialogFlags_ConfirmOverwrite);
        }
        ImGui::SameLine();
        if (ImGui::Button("Mount IMG", ImVec2(-FLT_MIN, 0))) {
            Frontend::CustomFileDialog::OpenDialog("MountSDDlgKey", "Mount SD Image", ".img", ".", "", 1, nullptr,
                                                    ImGuiFileDialogFlags_None);
        }
        if (ImGui::Button("Mount Folder", ImVec2(-FLT_MIN, 0))) {
            Frontend::CustomFileDialog::OpenDialog("MountFolderDlgKey", "Mount Host Folder", nullptr, ".");
        }
#endif
        ImGui::EndDisabled();
        if (cartridgeHasSD && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            if (ImGui::BeginItemTooltip()) {
                ImGui::TextUnformatted("SD Card is managed by the active cartridge.");
                ImGui::EndTooltip();
            }
        }
    }
}

static void DrawSettingsSaveState(AppState& state) {
    ImGui::SeparatorText("Save States");

#ifdef TARGET_WASM
    if (ImGui::Button("Save State", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
        std::string tempPath = "/tmp/save.savestate";
        if (state.backend->SaveState(tempPath)) {
            std::ifstream ifs(tempPath, std::ios::binary);
            std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            WebFileUtils::download_file("emulator_state.savestate", buffer.data(), buffer.size());
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load State", ImVec2(-FLT_MIN, 0))) {
        WebFileUtils::onFilePickedCallback = [&state](const char* filename, const uint8_t* data, int size) {
            std::string virtualPath = "/tmp/" + std::string(filename);
            FILE* f = fopen(virtualPath.c_str(), "wb");
            if (f) {
                fwrite(data, 1, size, f);
                fclose(f);
            }

            state.backend->Pause();
            state.backend->LoadState(virtualPath, state.emulation.forceLoadSaveState);
            Control::SyncUIStateFromEmulator(state);
        };
        WebFileUtils::open_browser_file_picker(".savestate");
    }
#else
    if (ImGui::Button("Save State", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
        std::string binName = "unknown";
        if (!state.rom.bin.empty()) {
            binName = std::filesystem::path(state.rom.bin).stem().string();
        }
        auto now = std::chrono::system_clock::now();
        std::time_t timeValue = std::chrono::system_clock::to_time_t(now);
        std::tm* timeStruct = std::localtime(&timeValue);
        std::ostringstream dateStr;
        dateStr << (timeStruct->tm_year + 1900) << (timeStruct->tm_mon + 1 < 10 ? "0" : "") << (timeStruct->tm_mon + 1)
                << (timeStruct->tm_mday < 10 ? "0" : "") << timeStruct->tm_mday << "_"
                << (timeStruct->tm_hour < 10 ? "0" : "") << timeStruct->tm_hour << (timeStruct->tm_min < 10 ? "0" : "")
                << timeStruct->tm_min << (timeStruct->tm_sec < 10 ? "0" : "") << timeStruct->tm_sec;
        std::string dateOutput = dateStr.str();
        std::string defaultName = "SIM65C02SST_" + binName + "_" + dateOutput;
        Frontend::CustomFileDialog::OpenDialog("SaveStateDlgKey", "Save State", ".savestate", ".", defaultName);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load State", ImVec2(-FLT_MIN, 0))) {
        Frontend::CustomFileDialog::OpenDialog("LoadStateDlgKey", "Load State", ".savestate", ".");
    }
#endif
}

static void DrawSettingsCRTPart1(AppState& state) {
    ImGui::SeparatorText("Visuals (CRT Part 1)");
    auto setCRTAll = [&](bool val) {
        state.crt.scanlines = state.crt.interlacing = state.crt.curvature = state.crt.chromatic = state.crt.blur =
            state.crt.shadowMask = state.crt.vignette = state.crt.cornerRounding = state.crt.glassGlare =
                state.crt.colorBleeding = state.crt.noise = state.crt.vsyncJitter = state.crt.phosphorDecay =
                    state.crt.bloom = state.crt.ghosting = state.crt.halation = state.crt.moire =
                        state.crt.sharpPixels = state.crt.humBar = val;
        state.crt.monitorType = CRTMonitorType::RGB;
        state.crt.gamma = val ? 2.75F : 2.2F;
    };
    if (ImGui::Button("All On", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
        setCRTAll(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("All Off", ImVec2(-FLT_MIN, 0))) {
        setCRTAll(false);
    }
    ImGui::TextUnformatted("Essentials");
    ImGui::Checkbox("Scanlines", &state.crt.scanlines);
    ImGui::Checkbox("Interlacing", &state.crt.interlacing);
    ImGui::Checkbox("Screen Curvature", &state.crt.curvature);
    ImGui::Checkbox("Chromatic Aberration", &state.crt.chromatic);
    ImGui::Checkbox("Phosphor Blur", &state.crt.blur);
    ImGui::Spacing();
    ImGui::TextUnformatted("Screen Physicality");
    ImGui::Checkbox("Shadow Mask", &state.crt.shadowMask);
    ImGui::Checkbox("Vignette", &state.crt.vignette);
    ImGui::Checkbox("Corner Rounding", &state.crt.cornerRounding);
    ImGui::Checkbox("Glass Glare", &state.crt.glassGlare);
}

static void DrawSettingsCRTPart2(AppState& state) {
    ImGui::SeparatorText("Visuals (CRT Part 2)");
    ImGui::TextUnformatted("Signal & Analog");
    ImGui::Checkbox("Color Bleeding", &state.crt.colorBleeding);
    ImGui::Checkbox("RF Noise", &state.crt.noise);
    ImGui::Checkbox("VSync Jitter", &state.crt.vsyncJitter);
    ImGui::Checkbox("Phosphor Decay", &state.crt.phosphorDecay);
    ImGui::Spacing();
    ImGui::TextUnformatted("Lighting");
    ImGui::Checkbox("Bloom", &state.crt.bloom);
    ImGui::Checkbox("Halation", &state.crt.halation);
    ImGui::Spacing();
    ImGui::TextUnformatted("Signal Advanced");
    ImGui::Checkbox("Ghosting (Echo)", &state.crt.ghosting);
    ImGui::Checkbox("Moiré Pattern", &state.crt.moire);
    ImGui::SliderFloat("Gamma", &state.crt.gamma, 1.0F, 3.5F, "%.2f");
    ImGui::Spacing();
    ImGui::TextUnformatted("Display Config");
    ImGui::Checkbox("Sharp Pixels", &state.crt.sharpPixels);
    ImGui::Checkbox("Hum Bar", &state.crt.humBar);
    static constexpr std::array<const char*, 4> monitorTypes = {"RGB", "Green P1", "Amber P3", "White P4"};
    int monitorIdx = static_cast<int>(state.crt.monitorType);
    if (ImGui::Combo("Monitor", &monitorIdx, monitorTypes.data(), static_cast<int>(monitorTypes.size()))) {
        state.crt.monitorType = static_cast<CRTMonitorType>(monitorIdx);
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Electron Beam");
    if (ImGui::Checkbox("Raster Beam Visualization", &state.crt.rasterBeam)) {
        state.backend->SetRasterBeamSlowMotion(state.crt.rasterBeam);
    }
}

static char nameBuf[64] = "My Cartridge";
static char authorBuf[64] = "Unknown";
static char descBuf[128] = "";
static char verBuf[16] = "1.1";
static int exportSidModel = 1;  // SID model: 0=6581, 1=8580

static std::string pendingManifestStr;

static void DrawExportCartridgePopup(AppState& state) {
    if (ImGui::BeginPopupModal("Export ROM to Cartridge###ExportCartridgePopup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", nameBuf, sizeof(nameBuf));
        ImGui::InputText("Author", authorBuf, sizeof(authorBuf));
        ImGui::InputText("Description", descBuf, sizeof(descBuf));
        ImGui::InputText("Version", verBuf, sizeof(verBuf));

        ImGui::SeparatorText("Hardware Configuration (Copied)");
        ImGui::Text("Target IPS: %d", state.emulation.instructionsPerFrame);
        ImGui::Text("GPU: %s", state.emulation.gpuEnabled ? "Enabled" : "Disabled");
        ImGui::Text("Cycle Accurate: %s", state.emulation.cycleAccurate ? "Enabled" : "Disabled");
        ImGui::Text("SID: %s", state.backend->GetSID().IsSoundEnabled() ? "Enabled" : "Disabled");
        
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("SID Model:");
        ImGui::SameLine();
        ImGui::PushItemWidth(100.0F * state.render.uiScale);
        const char* sidModels[] = { "MOS 6581", "MOS 8580" };
        ImGui::Combo("##ExportSIDModel", &exportSidModel, sidModels, 2);
        ImGui::PopItemWidth();
        
        ImGui::Text("ESP: %s", state.emulation.espEnabled ? "Enabled" : "Disabled");
        ImGui::Text("SD Card: %s", state.emulation.sdEnabled ? "Enabled" : "Disabled");

        ImGui::Separator();
        if (ImGui::Button("Export", ImVec2(120, 0))) {
            nlohmann::json manifest = CartridgeExporter::GenerateManifest(state, nameBuf, authorBuf, descBuf, verBuf, exportSidModel);
            pendingManifestStr = manifest.dump(2);
            
            std::filesystem::path binPath(state.rom.bin);
            std::string cartName = binPath.stem().string() + ".65c";
            
            Frontend::CustomFileDialog::OpenDialog("ExportCartridgeDlgKey", "Export Cartridge", ".65c", ".", cartName);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Export to URL", ImVec2(120, 0))) {
            nlohmann::json manifest = CartridgeExporter::GenerateManifest(state, nameBuf, authorBuf, descBuf, verBuf, exportSidModel);
            CartridgeExporter::ExportCartridgeToUrl(state, manifest.dump(2));
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void LoadDefaultSettings(AppState& state) {
    bool cycleOverridden = state.backend ? state.backend->GetCartridge().config.cycleAccurate.has_value() : false;
    if (!cycleOverridden) {
        state.emulation.cycleAccurate = true;
        if (state.backend) {
            state.backend->SetCycleAccurate(true);
        }
    }
    state.emulation.forceLoadSaveState = false;
    state.emulation.autoReload = true;
    Control::ConfigPlatform::SetAutoReload(state, true);
    state.emulation.sdLatencyEnabled = false;
    if (state.backend) {
        MutateSDCardSafely(*state.backend, [](SDCard& sd) { sd.SetReadLatencyEnabled(false); });
    }
    state.emulation.ramPowerOnPattern = false;
    if (state.backend) {
        state.backend->GetRAM().SetPowerOnPattern(false);
    }
    state.emulation.sidPhaseTrigger = true;
    state.emulation.sidADSRWarning = false;
    state.emulation.vramPixelInspector = false;

    state.crt.scanlines = false;
    state.crt.interlacing = true;
    state.crt.curvature = true;
    state.crt.chromatic = true;
    state.crt.blur = true;
    state.crt.shadowMask = true;
    state.crt.vignette = true;
    state.crt.cornerRounding = true;
    state.crt.glassGlare = true;
    state.crt.colorBleeding = true;
    state.crt.noise = true;
    state.crt.vsyncJitter = false;
    state.crt.phosphorDecay = false;
    state.crt.bloom = true;
    state.crt.halation = true;
    state.crt.ghosting = false;
    state.crt.moire = true;
    state.crt.gamma = 2.20F;
    state.crt.sharpPixels = true;
    state.crt.humBar = true;
    state.crt.monitorType = CRTMonitorType::RGB;
    state.crt.rasterBeam = false;
    if (state.backend) {
        state.backend->SetRasterBeamSlowMotion(false);
    }
    Control::ConfigManager::Save(state);
}

struct SettingsSnapshot {
    bool cycleAccurate;
    bool forceLoadSaveState;
    bool autoReload;
    bool sdLatencyEnabled;
    bool ramPowerOnPattern;
    bool sidPhaseTrigger;
    bool sidADSRWarning;
    bool vramPixelInspector;
    bool scanlines;
    bool interlacing;
    bool curvature;
    bool chromatic;
    bool blur;
    bool shadowMask;
    bool vignette;
    bool cornerRounding;
    bool glassGlare;
    bool colorBleeding;
    bool noise;
    bool vsyncJitter;
    bool phosphorDecay;
    bool bloom;
    bool halation;
    bool ghosting;
    bool moire;
    float gamma;
    bool sharpPixels;
    bool humBar;
    CRTMonitorType monitorType;
    bool rasterBeam;

    auto operator<=>(const SettingsSnapshot&) const = default;
};

static SettingsSnapshot CaptureSettings(const AppState& state) {
    return {
        .cycleAccurate = state.emulation.cycleAccurate,
        .forceLoadSaveState = state.emulation.forceLoadSaveState,
        .autoReload = state.emulation.autoReload,
        .sdLatencyEnabled = state.emulation.sdLatencyEnabled,
        .ramPowerOnPattern = state.emulation.ramPowerOnPattern,
        .sidPhaseTrigger = state.emulation.sidPhaseTrigger,
        .sidADSRWarning = state.emulation.sidADSRWarning,
        .vramPixelInspector = state.emulation.vramPixelInspector,
        .scanlines = state.crt.scanlines,
        .interlacing = state.crt.interlacing,
        .curvature = state.crt.curvature,
        .chromatic = state.crt.chromatic,
        .blur = state.crt.blur,
        .shadowMask = state.crt.shadowMask,
        .vignette = state.crt.vignette,
        .cornerRounding = state.crt.cornerRounding,
        .glassGlare = state.crt.glassGlare,
        .colorBleeding = state.crt.colorBleeding,
        .noise = state.crt.noise,
        .vsyncJitter = state.crt.vsyncJitter,
        .phosphorDecay = state.crt.phosphorDecay,
        .bloom = state.crt.bloom,
        .halation = state.crt.halation,
        .ghosting = state.crt.ghosting,
        .moire = state.crt.moire,
        .gamma = state.crt.gamma,
        .sharpPixels = state.crt.sharpPixels,
        .humBar = state.crt.humBar,
        .monitorType = state.crt.monitorType,
        .rasterBeam = state.crt.rasterBeam
    };
}

void DrawSettingsContent(AppState& state) {
    if (!state.backend) {
        return;
    }
    bool openExportCartridgePopup = false;
    const auto before = CaptureSettings(state);
    ImGui::BeginChild("SettingsContent", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if (ImGui::Button("Load Default")) {
        LoadDefaultSettings(state);
    }
    ImGui::Spacing();
    
    if (ImGui::BeginTable("SettingsLayoutTable", 3, ImGuiTableFlags_None)) {
        ImGui::TableNextColumn();
        DrawEmulationSettings(state);
        ImGui::Spacing();
        DrawScriptingSettings(state);
        ImGui::Spacing();
        DrawSDCardSettings(state);
        ImGui::Spacing();
        DrawSettingsSaveState(state);
        ImGui::Spacing();

        if (state.rom.loaded) {
            ImGui::SeparatorText("Export");
#ifdef TARGET_WASM
            ImGui::BeginDisabled(true);
            ImGui::Button("Export to Cartridge");
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                if (ImGui::BeginItemTooltip()) {
                    ImGui::TextUnformatted("Export to cartridge is not supported in the web version");
                    ImGui::EndTooltip();
                }
            }
            ImGui::EndDisabled();
#else
            if (ImGui::Button("Export to Cartridge")) {
                openExportCartridgePopup = true;
            }
#endif
            if (ImGui::Button("Export to URL")) {
                std::filesystem::path binPath(state.rom.bin);
                std::string romTitle = binPath.stem().empty() ? "My Cartridge" : binPath.stem().string();
                const auto& cart = state.backend->GetCartridge();
                std::string name = (cart.loaded && !cart.metadata.name.empty()) ? cart.metadata.name : romTitle;
                std::string author = (cart.loaded && !cart.metadata.author.empty()) ? cart.metadata.author : authorBuf;
                std::string desc = cart.loaded ? cart.metadata.description : descBuf;
                std::string ver = (cart.loaded && !cart.metadata.version.empty()) ? cart.metadata.version : verBuf;
                nlohmann::json manifest = CartridgeExporter::GenerateManifest(state, name, author, desc, ver, exportSidModel);
                CartridgeExporter::ExportCartridgeToUrl(state, manifest.dump(2));
            }
        }

        ImGui::TableNextColumn();
        DrawSettingsCRTPart1(state);

        ImGui::TableNextColumn();
        DrawSettingsCRTPart2(state);

        ImGui::EndTable();
    }
    
    if (openExportCartridgePopup) {
        ImGui::OpenPopup("ExportCartridgePopup");
    }
    DrawExportCartridgePopup(state);

    if (Frontend::CustomFileDialog::Display("ExportCartridgeDlgKey")) {
        if (Frontend::CustomFileDialog::IsOk()) {
            std::string outPath = Frontend::CustomFileDialog::GetFilePathName();
            if (CartridgeExporter::ExportCartridgeToFile(state, pendingManifestStr, outPath)) {
                Core::Logger::Info("Cartridge exported successfully to {}", outPath);
            } else {
                Core::Logger::Error("Failed to initialize zip for cartridge export: {}", outPath);
            }
        }
        Frontend::CustomFileDialog::Close();
    }

    ImGui::EndChild();

    if (before != CaptureSettings(state)) {
        Control::ConfigManager::Save(state);
    }
}

}  // namespace GUI
