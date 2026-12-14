#include "Frontend/GUI/Debugger/SettingsWindow.h"

#include <imgui.h>

#include <array>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SDUtils.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/Control/SettingsController.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Logger.h"

using namespace Control;
using namespace Hardware;

namespace GUI {

void SettingsPanel::ExportCartridgeToUrl(const SettingsController& settings, const std::string& manifestStr) {
    if (auto url = settings.BuildCartridgeShareUrl(manifestStr)) {
        Frontend::Platform::SetClipboardText(*url);
        Frontend::Platform::OpenURL(*url);
        Core::Logger::Info("URL copied to clipboard: {}", *url);
    } else {
        Core::Logger::Error("Failed to build cartridge share URL: {}", url.error());
    }
}

void SettingsPanel::DrawEmulationSettings(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    ImGui::SeparatorText("Emulation");
    const bool cycleOverridden = state.backend->GetCartridge().config.cycleAccurate.has_value();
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
    if (!Frontend::Platform::SupportsAutoReload()) {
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
    } else if (ImGui::Checkbox("Auto-Reload Bin", &state.emulation.autoReload)) {
        state.backend->SetAutoReload(state.emulation.autoReload);
    }

    if (ImGui::Checkbox("Random SD Read Latency", &state.emulation.sdLatencyEnabled)) {
        ctx.settings.MutateSDCardSafely([&state](SDCard& sd) {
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

void SettingsPanel::DrawScriptingSettings(DebuggerContext& ctx) {
    AppState& state = ctx.state;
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

        const bool supported = Frontend::Platform::SupportsScripts();
        ImGui::BeginDisabled(!supported);
        if (ImGui::Button("Load & Run Script (.s65)", ImVec2(-FLT_MIN, 0))) {
            Frontend::Platform::OpenFile(
                {
                    .key = "LoadScriptDlgKey",
                    .title = "Load S65 Script",
                    .nativeFilters = ".s65",
                    .webAccept = ".s65",
                },
                [&session = ctx.session](const Frontend::Platform::PickedFile& picked) {
                    if (picked.isInMemory) {
                        session.LoadScriptFromMemory(picked.pathOrName, picked.bytes);
                    } else {
                        session.LoadScript(picked.pathOrName);
                    }
                });
        }
        ImGui::EndDisabled();
        if (!supported && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            if (ImGui::BeginItemTooltip()) {
                ImGui::TextUnformatted("S65 scripting is not supported in the web build yet.");
                ImGui::EndTooltip();
            }
        }
    }
}

void SettingsPanel::DrawSDCardSettings(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    ImGui::SeparatorText("Storage (SD Card)");

    const bool cartridgeHasSD = !state.backend->GetCartridge().sdCardPath.empty();
    const bool sdMounted = state.backend->GetSDCard().IsMounted();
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
                ctx.settings.MutateSDCardSafely([](SDCard& sd) { sd.SyncFromHost(); });
            }
            ImGui::SameLine();
            if (ImGui::Button("Unmount SD Card", ImVec2(-FLT_MIN, 0))) {
                ctx.settings.MutateSDCardSafely([](SDCard& sd) { sd.Unmount(); });
            }
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("SD Card Mounted");
            ImGui::PopStyleColor();
            if (!Frontend::Platform::SupportsLocalFilesystem()) {
                if (ImGui::Button("Save Changes", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
                    const std::string path = state.backend->GetSDCard().GetMountedPath();
                    if (!path.empty()) {
                        std::ifstream ifs(path, std::ios::binary);
                        if (ifs.is_open()) {
                            std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)),
                                                        std::istreambuf_iterator<char>());
                            const std::string filename = std::filesystem::path(path).filename().string();
                            Frontend::Platform::DownloadBytes(filename, buffer);
                        }
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Unmount", ImVec2(-FLT_MIN, 0))) {
                    ctx.settings.MutateSDCardSafely([](SDCard& sd) { sd.Unmount(); });
                }
            } else {
                if (ImGui::Button("Unmount SD Card", ImVec2(-FLT_MIN, 0))) {
                    ctx.settings.MutateSDCardSafely([](SDCard& sd) { sd.Unmount(); });
                }
            }
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.0F, 0.0F, 1.0F));
        ImGui::TextUnformatted("SD Card Not Mounted");
        ImGui::PopStyleColor();
        ImGui::BeginDisabled(cartridgeHasSD);
        if (ImGui::Button("Create New", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
            if (Frontend::Platform::SupportsLocalFilesystem()) {
                Frontend::Platform::SaveFile(
                    {
                        .key = "CreateSDDlgKey",
                        .title = "Save New SD Image",
                        .nativeFilters = ".img",
                        .showOverwriteConfirmation = true,
                    },
                    [&session = ctx.session](const std::string& path) {
                        session.CreateAndMountSDImage(path, false);
                    });
            } else {
                ctx.session.CreateAndMountSDImage("temp.img", true);
                if (Control::IsSDCardEnabled(state)) {
                    state.popups.sdCardWebWarning = true;
                }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Mount IMG", ImVec2(-FLT_MIN, 0))) {
            Frontend::Platform::OpenFile(
                {
                    .key = "MountSDDlgKey",
                    .title = "Mount SD Image",
                    .nativeFilters = ".img",
                    .webAccept = ".img",
                },
                [&session = ctx.session](const Frontend::Platform::PickedFile& picked) {
                    if (picked.isInMemory) {
                        session.MountSDImageFromMemory(picked.pathOrName, picked.bytes);
                    } else {
                        session.MountSDImage(picked.pathOrName);
                    }
                });
        }
        if (Frontend::Platform::SupportsLocalFilesystem()) {
            if (ImGui::Button("Mount Folder", ImVec2(-FLT_MIN, 0))) {
                Frontend::Platform::OpenDirectory(
                    {
                        .key = "MountFolderDlgKey",
                        .title = "Mount Host Folder",
                    },
                    [&session = ctx.session](const std::string& folderPath) {
                        session.RequestMountFolder(folderPath);
                    });
            }
        }
        ImGui::EndDisabled();
        if (cartridgeHasSD && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            if (ImGui::BeginItemTooltip()) {
                ImGui::TextUnformatted("SD Card is managed by the active cartridge.");
                ImGui::EndTooltip();
            }
        }
    }
}

void SettingsPanel::DrawSaveStateSettings(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    ImGui::SeparatorText("Save States");

    if (ImGui::Button("Save State", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
        if (Frontend::Platform::SupportsLocalFilesystem()) {
            std::string binName = "unknown";
            if (!state.rom.bin.empty()) {
                binName = std::filesystem::path(state.rom.bin).stem().string();
            }
            const auto now = std::chrono::system_clock::now();
            const std::time_t timeValue = std::chrono::system_clock::to_time_t(now);
            std::tm* timeStruct = std::localtime(&timeValue);
            std::string dateOutput = "00000000_000000";
            if (timeStruct != nullptr) {
                std::ostringstream dateStr;
                dateStr << (timeStruct->tm_year + 1900) << (timeStruct->tm_mon + 1 < 10 ? "0" : "")
                        << (timeStruct->tm_mon + 1) << (timeStruct->tm_mday < 10 ? "0" : "") << timeStruct->tm_mday
                        << "_" << (timeStruct->tm_hour < 10 ? "0" : "") << timeStruct->tm_hour
                        << (timeStruct->tm_min < 10 ? "0" : "") << timeStruct->tm_min
                        << (timeStruct->tm_sec < 10 ? "0" : "") << timeStruct->tm_sec;
                dateOutput = dateStr.str();
            }
            const std::string defaultName = "SIM65C02SST_" + binName + "_" + dateOutput;
            Frontend::Platform::SaveFile(
                {
                    .key = "SaveStateDlgKey",
                    .title = "Save State",
                    .nativeFilters = ".savestate",
                    .defaultFileName = defaultName,
                },
                [&session = ctx.session](const std::string& path) { session.SaveState(path); });
        } else {
            const std::string tempPath = "/tmp/save.savestate";
            if (ctx.session.SaveState(tempPath)) {
                std::ifstream ifs(tempPath, std::ios::binary);
                std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
                Frontend::Platform::DownloadBytes("emulator_state.savestate", buffer);
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load State", ImVec2(-FLT_MIN, 0))) {
        Frontend::Platform::OpenFile(
            {
                .key = "LoadStateDlgKey",
                .title = "Load State",
                .nativeFilters = ".savestate",
                .webAccept = ".savestate",
            },
            [&session = ctx.session](const Frontend::Platform::PickedFile& picked) {
                if (picked.isInMemory) {
                    session.LoadSavestateFromMemory(picked.bytes, "/tmp/" + picked.pathOrName);
                } else {
                    session.LoadState(picked.pathOrName);
                }
            });
    }
}

void SettingsPanel::DrawCRTSettingsPart1(DebuggerContext& ctx) {
    AppState& state = ctx.state;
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

void SettingsPanel::DrawCRTSettingsPart2(DebuggerContext& ctx) {
    AppState& state = ctx.state;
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

void SettingsPanel::DrawExportCartridgePopup(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    if (ImGui::BeginPopupModal("Export ROM to Cartridge###ExportCartridgePopup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", nameBuf_.data(), nameBuf_.size());
        ImGui::InputText("Author", authorBuf_.data(), authorBuf_.size());
        ImGui::InputText("Description", descBuf_.data(), descBuf_.size());
        ImGui::InputText("Version", verBuf_.data(), verBuf_.size());

        ImGui::SeparatorText("Hardware Configuration (Copied)");
        ImGui::Text("Target IPS: %d", state.emulation.instructionsPerFrame);
        ImGui::Text("GPU: %s", state.emulation.gpuEnabled ? "Enabled" : "Disabled");
        ImGui::Text("Cycle Accurate: %s", state.emulation.cycleAccurate ? "Enabled" : "Disabled");
        ImGui::Text("SID: %s", state.backend->GetSID().IsSoundEnabled() ? "Enabled" : "Disabled");

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("SID Model:");
        ImGui::SameLine();
        ImGui::PushItemWidth(100.0F * ctx.uiScale);
        static constexpr std::array<const char*, 2> sidModels = {"MOS 6581", "MOS 8580"};
        ImGui::Combo("##ExportSIDModel", &exportSidModel_, sidModels.data(), static_cast<int>(sidModels.size()));
        ImGui::PopItemWidth();

        ImGui::Text("ESP: %s", state.emulation.espEnabled ? "Enabled" : "Disabled");
        ImGui::Text("SD Card: %s", state.emulation.sdEnabled ? "Enabled" : "Disabled");

        ImGui::Separator();
        if (ImGui::Button("Export", ImVec2(120, 0))) {
            nlohmann::json manifest = ctx.settings.BuildCartridgeManifest(
                nameBuf_.data(), authorBuf_.data(), descBuf_.data(), verBuf_.data(), exportSidModel_);
            std::string manifestStr = manifest.dump(2);

            const std::filesystem::path binPath(state.rom.bin);
            const std::string cartName = binPath.stem().string() + ".65c";

            Frontend::Platform::SaveFile(
                {
                    .key = "ExportCartridgeDlgKey",
                    .title = "Export Cartridge",
                    .nativeFilters = ".65c",
                    .defaultFileName = cartName,
                },
                [&settings = ctx.settings, manifestStr = std::move(manifestStr)](const std::string& outPath) {
                    if (settings.ExportCartridgeToFile(manifestStr, outPath)) {
                        Core::Logger::Info("Cartridge exported successfully to {}", outPath);
                    } else {
                        Core::Logger::Error("Failed to initialize zip for cartridge export: {}", outPath);
                    }
                });
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Export to URL", ImVec2(120, 0))) {
            nlohmann::json manifest = ctx.settings.BuildCartridgeManifest(
                nameBuf_.data(), authorBuf_.data(), descBuf_.data(), verBuf_.data(), exportSidModel_);
            ExportCartridgeToUrl(ctx.settings, manifest.dump(2));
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

void SettingsPanel::Draw(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    if (!state.backend) {
        return;
    }

    bool openExportCartridgePopup = false;
    ImGui::BeginChild("SettingsContent", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);

    if (ImGui::Button("Load Default")) {
        ctx.settings.LoadDefaults();
    }
    ImGui::Spacing();

    if (ImGui::BeginTable("SettingsLayoutTable", 3, ImGuiTableFlags_None)) {
        ImGui::TableNextColumn();
        DrawEmulationSettings(ctx);
        ImGui::Spacing();
        DrawScriptingSettings(ctx);
        ImGui::Spacing();
        DrawSDCardSettings(ctx);
        ImGui::Spacing();
        DrawSaveStateSettings(ctx);
        ImGui::Spacing();

        if (state.rom.loaded) {
            ImGui::SeparatorText("Export");
            const bool exportSupported = Frontend::Platform::SupportsCartridgeExport();
            ImGui::BeginDisabled(!exportSupported);
            if (ImGui::Button("Export to Cartridge")) {
                openExportCartridgePopup = true;
            }
            ImGui::EndDisabled();
            if (!exportSupported && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                if (ImGui::BeginItemTooltip()) {
                    ImGui::TextUnformatted("Export to cartridge is not supported in the web version");
                    ImGui::EndTooltip();
                }
            }
            if (ImGui::Button("Export to URL")) {
                const std::filesystem::path binPath(state.rom.bin);
                const std::string romTitle = binPath.stem().empty() ? "My Cartridge" : binPath.stem().string();
                const auto& cart = state.backend->GetCartridge();
                const std::string name = (cart.loaded && !cart.metadata.name.empty()) ? cart.metadata.name : romTitle;
                const std::string author = (cart.loaded && !cart.metadata.author.empty()) ? cart.metadata.author : authorBuf_.data();
                const std::string desc = cart.loaded ? cart.metadata.description : descBuf_.data();
                const std::string ver = (cart.loaded && !cart.metadata.version.empty()) ? cart.metadata.version : verBuf_.data();
                nlohmann::json manifest =
                    ctx.settings.BuildCartridgeManifest(name, author, desc, ver, exportSidModel_);
                ExportCartridgeToUrl(ctx.settings, manifest.dump(2));
            }
        }

        ImGui::TableNextColumn();
        DrawCRTSettingsPart1(ctx);

        ImGui::TableNextColumn();
        DrawCRTSettingsPart2(ctx);

        ImGui::EndTable();
    }

    if (openExportCartridgePopup) {
        ImGui::OpenPopup("ExportCartridgePopup");
    }
    DrawExportCartridgePopup(ctx);

    ImGui::EndChild();

    ctx.settings.SaveIfDirty();
}

}  // namespace GUI
