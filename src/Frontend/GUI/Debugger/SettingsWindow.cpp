#include "Frontend/GUI/Debugger/SettingsWindow.h"

#include <imgui.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/CartridgeExporter.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/SDUtils.h"
#include "Frontend/Control/SettingsController.h"
#include "Frontend/Control/StorageScriptController.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformInput.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Logger.h"

namespace GUI {

void SettingsPanel::ExportCartridgeToUrl(DebuggerContext& ctx, const std::string& manifestStr) {
    if (auto url = Control::CartridgeExporter::BuildCartridgeShareUrl(ctx.backend, ctx.rom, manifestStr)) {
        Frontend::Platform::SetClipboardText(*url);
        Frontend::Platform::OpenURL(*url);
        Core::Logger::Info("URL copied to clipboard: {}", *url);
    } else {
        Core::Logger::Error("Failed to build cartridge share URL: {}", url.error());
    }
}

void SettingsPanel::DrawEmulationSettings(DebuggerContext& ctx) {
    ImGui::SeparatorText("Emulation");
    const bool cycleOverridden = ctx.backend->GetCartridge().config.cycleAccurate.has_value();
    ImGui::BeginDisabled(cycleOverridden);
    if (ImGui::Checkbox("Cycle-Accurate", &ctx.emulation.cycleAccurate)) {
        ctx.settings.SetCycleAccurate(ctx.emulation.cycleAccurate);
    }
    ImGui::EndDisabled();
    if (cycleOverridden && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (ImGui::BeginItemTooltip()) {
            ImGui::TextUnformatted("Managed by Cartridge");
            ImGui::EndTooltip();
        }
    }

    ImGui::Checkbox("Force load savestate", &ctx.emulation.forceLoadSaveState);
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
    } else if (ImGui::Checkbox("Auto-Reload Bin", &ctx.emulation.autoReload)) {
        ctx.settings.SetAutoReload(ctx.emulation.autoReload);
    }

    if (ImGui::Checkbox("Random SD Read Latency", &ctx.emulation.sdLatencyEnabled)) {
        ctx.settings.SetSDLatencyEnabled(ctx.emulation.sdLatencyEnabled);
    }
    if (ImGui::Checkbox("Random RAM at Power-On", &ctx.emulation.ramPowerOnPattern)) {
        ctx.settings.SetRamPowerOnPattern(ctx.emulation.ramPowerOnPattern);
    }
    ImGui::SetItemTooltip("Fills RAM with random bytes on next Reset to catch uninitialized variables.");
    ImGui::Checkbox("Phase Trigger (Wave Stabilization)", &ctx.emulation.sidPhaseTrigger);
    ImGui::SetItemTooltip("Locks voice preview waveform to phase reset/zero-crossing to keep waves static for observing Pulse Width (PW) changes.");
    ImGui::Checkbox("SID ADSR Bug Warning", &ctx.emulation.sidADSRWarning);
    ImGui::SetItemTooltip("Displays a warning indicator in the SID Viewer when rapid Gate transitions cause an ADSR delay bug.");
    ImGui::Checkbox("VRAM Pixel Inspector", &ctx.emulation.vramPixelInspector);
    ImGui::SetItemTooltip("Enables tooltip inspection and pixel locking on click in the VRAM Viewer.");
}

void SettingsPanel::DrawScriptingSettings(DebuggerContext& ctx) {
    ImGui::SeparatorText("Scripting");

    if (ctx.script.loaded) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
        ImGui::TextUnformatted("Script Loaded & Running");
        ImGui::PopStyleColor();
        if (ImGui::Button("Stop Script", ImVec2(-FLT_MIN, 0))) {
            ctx.storage.StopScript();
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
                [&storage = ctx.storage](const Frontend::Platform::PickedFile& picked) {
                    if (picked.isInMemory) {
                        storage.LoadScriptFromMemory(picked.pathOrName, picked.bytes);
                    } else {
                        storage.LoadScript(picked.pathOrName);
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
    ImGui::SeparatorText("Storage (SD Card)");

    const bool cartridgeHasSD = !ctx.backend->GetCartridge().sdCardPath.empty();
    const auto& sdCard = ctx.backend->GetSDCard();
    if (sdCard.IsMounted()) {
        if (sdCard.IsFolderMount()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("SD Host Folder Mounted");
            ImGui::PopStyleColor();
            ImGui::Text("Path: %s", sdCard.GetMountedPath().c_str());
            if (sdCard.IsDeletionAllowed()) {
                ImGui::TextUnformatted("Host Deletions: Allowed");
            } else {
                ImGui::TextUnformatted("Host Deletions: Restricted");
            }
            if (ImGui::Button("Sync Folder", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
                ctx.storage.MutateSDCardSafely([](Hardware::SDCard& sd) { sd.SyncFromHost(); });
            }
            ImGui::SameLine();
            if (ImGui::Button("Unmount SD Card", ImVec2(-FLT_MIN, 0))) {
                ctx.storage.MutateSDCardSafely([](Hardware::SDCard& sd) { sd.Unmount(); });
            }
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 1.0F, 0.0F, 1.0F));
            ImGui::TextUnformatted("SD Card Mounted");
            ImGui::PopStyleColor();
            if (!Frontend::Platform::SupportsLocalFilesystem()) {
                if (ImGui::Button("Save Changes", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
                    std::string filename;
                    if (auto bytes = ctx.storage.ReadMountedSDImageBytes(filename)) {
                        Frontend::Platform::DownloadBytes(filename, *bytes);
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Unmount", ImVec2(-FLT_MIN, 0))) {
                    ctx.storage.MutateSDCardSafely([](Hardware::SDCard& sd) { sd.Unmount(); });
                }
            } else {
                if (ImGui::Button("Unmount SD Card", ImVec2(-FLT_MIN, 0))) {
                    ctx.storage.MutateSDCardSafely([](Hardware::SDCard& sd) { sd.Unmount(); });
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
                    [&storage = ctx.storage](const std::string& path) {
                        storage.CreateAndMountSDImage(path, false);
                    });
            } else {
                ctx.storage.CreateAndMountSDImage("temp.img", true);
                if (Control::IsSDCardEnabled(ctx.backend)) {
                    ctx.popups.sdCardWebWarning = true;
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
                [&storage = ctx.storage](const Frontend::Platform::PickedFile& picked) {
                    if (picked.isInMemory) {
                        storage.MountSDImageFromMemory(picked.pathOrName, picked.bytes);
                    } else {
                        storage.MountSDImage(picked.pathOrName);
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
                    [&storage = ctx.storage](const std::string& folderPath) {
                        storage.RequestMountFolder(folderPath);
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
    ImGui::SeparatorText("Save States");

    if (ImGui::Button("Save State", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
        if (Frontend::Platform::SupportsLocalFilesystem()) {
            std::string binName = "unknown";
            if (!ctx.rom.bin.empty()) {
                binName = std::filesystem::path(ctx.rom.bin).stem().string();
            }
            const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
            const std::string defaultName = std::format("SIM65C02SST_{}_{:%Y%m%d_%H%M%S}", binName, now);
            Frontend::Platform::SaveFile(
                {
                    .key = "SaveStateDlgKey",
                    .title = "Save State",
                    .nativeFilters = ".savestate",
                    .defaultFileName = defaultName,
                },
                [&storage = ctx.storage](const std::string& path) { storage.SaveState(path); });
        } else {
            std::string filename;
            if (auto bytes = ctx.storage.ExportSavestateBytes(filename)) {
                Frontend::Platform::DownloadBytes(filename, *bytes);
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
            [&storage = ctx.storage](const Frontend::Platform::PickedFile& picked) {
                if (picked.isInMemory) {
                    storage.LoadSavestateFromMemory(picked.bytes, picked.pathOrName);
                } else {
                    storage.LoadState(picked.pathOrName);
                }
            });
    }
}

void SettingsPanel::DrawCRTSettingsPart1(DebuggerContext& ctx) {
    ImGui::SeparatorText("Visuals (CRT Part 1)");
    if (ImGui::Button("All On", ImVec2(ImGui::GetContentRegionAvail().x * 0.5F, 0))) {
        ctx.settings.SetAllCRTFilters(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("All Off", ImVec2(-FLT_MIN, 0))) {
        ctx.settings.SetAllCRTFilters(false);
    }
    ImGui::TextUnformatted("Essentials");
    ImGui::Checkbox("Scanlines", &ctx.crt.scanlines);
    ImGui::Checkbox("Interlacing", &ctx.crt.interlacing);
    ImGui::Checkbox("Screen Curvature", &ctx.crt.curvature);
    ImGui::Checkbox("Chromatic Aberration", &ctx.crt.chromatic);
    ImGui::Checkbox("Phosphor Blur", &ctx.crt.blur);
    ImGui::Spacing();
    ImGui::TextUnformatted("Screen Physicality");
    ImGui::Checkbox("Shadow Mask", &ctx.crt.shadowMask);
    ImGui::Checkbox("Vignette", &ctx.crt.vignette);
    ImGui::Checkbox("Corner Rounding", &ctx.crt.cornerRounding);
    ImGui::Checkbox("Glass Glare", &ctx.crt.glassGlare);
}

void SettingsPanel::DrawCRTSettingsPart2(DebuggerContext& ctx) {
    ImGui::SeparatorText("Visuals (CRT Part 2)");
    ImGui::TextUnformatted("Signal & Analog");
    ImGui::Checkbox("Color Bleeding", &ctx.crt.colorBleeding);
    ImGui::Checkbox("RF Noise", &ctx.crt.noise);
    ImGui::Checkbox("VSync Jitter", &ctx.crt.vsyncJitter);
    ImGui::Checkbox("Phosphor Decay", &ctx.crt.phosphorDecay);
    ImGui::Spacing();
    ImGui::TextUnformatted("Lighting");
    ImGui::Checkbox("Bloom", &ctx.crt.bloom);
    ImGui::Checkbox("Halation", &ctx.crt.halation);
    ImGui::Spacing();
    ImGui::TextUnformatted("Signal Advanced");
    ImGui::Checkbox("Ghosting (Echo)", &ctx.crt.ghosting);
    ImGui::Checkbox("Moiré Pattern", &ctx.crt.moire);
    ImGui::SliderFloat("Gamma", &ctx.crt.gamma, 1.0F, 3.5F, "%.2f");
    ImGui::Spacing();
    ImGui::TextUnformatted("Display Config");
    ImGui::Checkbox("Sharp Pixels", &ctx.crt.sharpPixels);
    ImGui::Checkbox("Hum Bar", &ctx.crt.humBar);
    static constexpr std::array<const char*, 4> monitorTypes = {"RGB", "Green P1", "Amber P3", "White P4"};
    int monitorIdx = static_cast<int>(ctx.crt.monitorType);
    if (ImGui::Combo("Monitor", &monitorIdx, monitorTypes.data(), static_cast<int>(monitorTypes.size()))) {
        ctx.crt.monitorType = static_cast<Control::CRTMonitorType>(monitorIdx);
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Electron Beam");
    if (ImGui::Checkbox("Raster Beam Visualization", &ctx.crt.rasterBeam)) {
        ctx.settings.SetRasterBeamSlowMotion(ctx.crt.rasterBeam);
    }
}

void SettingsPanel::DrawExportCartridgePopup(DebuggerContext& ctx) {
    if (ImGui::BeginPopupModal("Export ROM to Cartridge###ExportCartridgePopup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", nameBuf_.data(), nameBuf_.size());
        ImGui::InputText("Author", authorBuf_.data(), authorBuf_.size());
        ImGui::InputText("Description", descBuf_.data(), descBuf_.size());
        ImGui::InputText("Version", verBuf_.data(), verBuf_.size());

        ImGui::SeparatorText("Hardware Configuration (Copied)");
        ImGui::Text("Target IPS: %d", ctx.emulation.instructionsPerFrame);
        ImGui::Text("GPU: %s", ctx.emulation.gpuEnabled ? "Enabled" : "Disabled");
        ImGui::Text("Cycle Accurate: %s", ctx.emulation.cycleAccurate ? "Enabled" : "Disabled");
        ImGui::Text("SID: %s", ctx.backend->GetSID().IsSoundEnabled() ? "Enabled" : "Disabled");

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("SID Model:");
        ImGui::SameLine();
        ImGui::PushItemWidth(100.0F * ctx.uiScale);
        static constexpr std::array<const char*, 2> sidModels = {"MOS 6581", "MOS 8580"};
        int sidModelIdx = (exportSidModel_ == Hardware::SIDModel::MOS6581) ? 0 : 1;
        if (ImGui::Combo("##ExportSIDModel", &sidModelIdx, sidModels.data(), static_cast<int>(sidModels.size()))) {
            exportSidModel_ = (sidModelIdx == 0) ? Hardware::SIDModel::MOS6581 : Hardware::SIDModel::MOS8580;
        }
        ImGui::PopItemWidth();

        ImGui::Text("ESP: %s", ctx.emulation.espEnabled ? "Enabled" : "Disabled");
        ImGui::Text("SD Card: %s", ctx.emulation.sdEnabled ? "Enabled" : "Disabled");

        ImGui::Separator();
        if (ImGui::Button("Export", ImVec2(120, 0))) {
            std::string manifestStr = Control::CartridgeExporter::GenerateManifest(
                ctx.backend, ctx.emulation, nameBuf_.data(), authorBuf_.data(), descBuf_.data(), verBuf_.data(),
                exportSidModel_).dump(2);

            const std::filesystem::path binPath(ctx.rom.bin);
            const std::string cartName = binPath.stem().string() + ".65c";

            Frontend::Platform::SaveFile(
                {
                    .key = "ExportCartridgeDlgKey",
                    .title = "Export Cartridge",
                    .nativeFilters = ".65c",
                    .defaultFileName = cartName,
                },
                [backend = ctx.backend, &rom = ctx.rom, manifestStr = std::move(manifestStr)](const std::string& outPath) {
                    if (Control::CartridgeExporter::ExportCartridgeToFile(backend, rom, manifestStr, outPath)) {
                        Core::Logger::Info("Cartridge exported successfully to {}", outPath);
                    } else {
                        Core::Logger::Error("Failed to initialize zip for cartridge export: {}", outPath);
                    }
                });
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Export to URL", ImVec2(120, 0))) {
            const std::string manifestStr = Control::CartridgeExporter::GenerateManifest(
                ctx.backend, ctx.emulation, nameBuf_.data(), authorBuf_.data(), descBuf_.data(), verBuf_.data(),
                exportSidModel_).dump(2);
            ExportCartridgeToUrl(ctx, manifestStr);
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
    if (!ctx.backend) {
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

        if (ctx.rom.loaded) {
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
                const std::filesystem::path binPath(ctx.rom.bin);
                const std::string romTitle = binPath.stem().empty() ? "My Cartridge" : binPath.stem().string();
                const auto& cart = ctx.backend->GetCartridge();
                const std::string name = (cart.loaded && !cart.metadata.name.empty()) ? cart.metadata.name : romTitle;
                const std::string author = (cart.loaded && !cart.metadata.author.empty()) ? cart.metadata.author : authorBuf_.data();
                const std::string desc = cart.loaded ? cart.metadata.description : descBuf_.data();
                const std::string ver = (cart.loaded && !cart.metadata.version.empty()) ? cart.metadata.version : verBuf_.data();
                const std::string manifestStr = Control::CartridgeExporter::GenerateManifest(
                    ctx.backend, ctx.emulation, name, author, desc, ver, exportSidModel_).dump(2);
                ExportCartridgeToUrl(ctx, manifestStr);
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
