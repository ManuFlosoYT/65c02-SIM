#include "Frontend/GUI/ControlWindow.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Frontend/Control/RecordingController.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/GUI/RegistersWindow.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"

using namespace Control;
using namespace Core;
using namespace Hardware;

namespace GUI {

namespace {

std::string FormatRuntimeStatsTooltip(const Backend::IEmulatorBackend* backend, const Core::RuntimeStats& stats) {
    std::string text = "Simulation Rate\n";
    text += std::format("Cycles/s: {}\n", stats.cyclesPerSecond);
    if (backend != nullptr && backend->IsGPUEnabled()) {
        const double gpuPercent = stats.cyclesPerSecond > 0
                                      ? (static_cast<double>(stats.gpuCyclesPerSecond) * 100.0 /
                                         static_cast<double>(stats.cyclesPerSecond))
                                      : 0.0;
        text += std::format("CPU Cycles/s: {}\n", stats.cpuCyclesPerSecond);
        text += std::format("GPU Cycles/s: {} ({:.2f}%)\n", stats.gpuCyclesPerSecond, gpuPercent);
    }
    text += std::format("Instructions/s: {}\n", stats.instructionsPerSecond);
    text += std::format("Slices/s: {}\n\n", stats.slicesPerSecond);

    text += "Batch & Components\n";
    const double avgBatchUs = static_cast<double>(stats.avgBatchDurationNs) / 1000.0;
    const double lastBatchUs = static_cast<double>(stats.lastBatchDurationNs) / 1000.0;
    text += std::format("Avg Batch Time: {:.2f} us\n", avgBatchUs);
    text += std::format("Last Batch Time: {:.2f} us\n", lastBatchUs);
    const uint64_t refCycles = stats.avgBatchCycles > 0 ? stats.avgBatchCycles : stats.lastBatchCycles;
    text += std::format("Batch Cycles: {}\n", refCycles);
    text += std::format("Batches/s: {}\n", stats.batchesPerSecond);

    std::vector<std::string> activeComponents;
    std::unordered_set<const Hardware::IBusDevice*> seenDevices;
    if (backend != nullptr) {
        for (const auto& reg : backend->GetMem().GetRegisteredDevices()) {
            if (reg.enabled && reg.device != nullptr && !seenDevices.contains(reg.device)) {
                seenDevices.insert(reg.device);
                activeComponents.push_back(reg.device->GetName());
            }
        }
    }

    const size_t compCount = std::max<size_t>(1, activeComponents.size());
    const uint64_t refBatchNs = stats.avgBatchDurationNs > 0 ? stats.avgBatchDurationNs : stats.lastBatchDurationNs;
    const double timePerCompBatchUs = (static_cast<double>(refBatchNs) / 1000.0) / static_cast<double>(compCount);
    const double timePerCompCycleNs = refCycles > 0
                                          ? (static_cast<double>(refBatchNs) /
                                             (static_cast<double>(compCount) * static_cast<double>(refCycles)))
                                          : 0.0;

    std::string compListStr;
    for (size_t i = 0; i < activeComponents.size(); ++i) {
        if (i > 0) {
            compListStr += ", ";
        }
        compListStr += activeComponents[i];
    }
    text += std::format("Active Bus Devices ({}): {}\n", activeComponents.size(), compListStr);
    text += std::format("Avg / Component (Batch): {:.2f} us\n", timePerCompBatchUs);
    text += std::format("Avg / Component (Cycle): {:.2f} ns\n\n", timePerCompCycleNs);

    text += "Scheduler (Last 1s)\n";
    const double emuMs = static_cast<double>(stats.emulationNanoseconds) / 1'000'000.0;
    const double sleepMs = static_cast<double>(stats.sleepNanoseconds) / 1'000'000.0;
    const double lateMs = static_cast<double>(stats.lateNanoseconds) / 1'000'000.0;
    text += std::format("Emulation: {:.2f} ms ({:.1f}% load)\n", emuMs, emuMs / 10.0);
    text += std::format("Sleep: {:.2f} ms ({:.1f}% idle)\n", sleepMs, sleepMs / 10.0);
    text += std::format("Late: {:.2f} ms", lateMs);
    return text;
}

void DrawAudioVideoControls(Backend::IEmulatorBackend* backend, EmulationState& emulation, float uiScale) {
    const Core::Cartridge* cart = backend != nullptr ? &backend->GetCartridge() : nullptr;
    const bool gpuOverridden = cart != nullptr && cart->config.gpuEnabled.has_value();
    ImGui::BeginDisabled(gpuOverridden || backend == nullptr);
    if (ImGui::Checkbox("GPU", &emulation.gpuEnabled)) {
        if (backend != nullptr) {
            backend->SetGPUEnabled(emulation.gpuEnabled);
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (gpuOverridden) {
            ImGui::TextUnformatted("Managed by Cartridge");
        } else {
            ImGui::TextUnformatted("Enable/Disable Graphics Processing Unit (GPU)");
        }
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    bool soundEnabled = backend != nullptr ? backend->GetSID().IsSoundEnabled() : true;
    const bool sidOverridden = cart != nullptr && cart->config.sidEnabled.has_value();
    ImGui::BeginDisabled(sidOverridden || backend == nullptr);
    if (ImGui::Checkbox("SID", &soundEnabled)) {
        if (backend != nullptr) {
            backend->GetSID().EnableSound(soundEnabled);
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (sidOverridden) {
            ImGui::TextUnformatted("Managed by Cartridge");
        } else {
            ImGui::TextUnformatted("Enable/Disable Sound Interface Device (SID)");
        }
        ImGui::EndTooltip();
    }

    if (soundEnabled) {
        ImGui::SameLine();
        const bool sidModelOverridden = cart != nullptr && cart->config.sidModel.has_value();
        ImGui::BeginDisabled(sidModelOverridden || backend == nullptr);
        ImGui::PushItemWidth(150.0F * uiScale);
        const char* sidModels[] = {"MOS 6581", "MOS 8580"};
        int currentSIDModel =
            (backend != nullptr && backend->GetSID().GetModel() == Hardware::SIDModel::MOS6581) ? 0 : 1;
        if (ImGui::Combo("##SIDModel", &currentSIDModel, sidModels, 2)) {
            if (backend != nullptr) {
                backend->GetSID().SetModel(
                    currentSIDModel == 0 ? Hardware::SIDModel::MOS6581 : Hardware::SIDModel::MOS8580);
            }
        }
        ImGui::PopItemWidth();
        ImGui::EndDisabled();
        if (sidModelOverridden && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            if (ImGui::BeginItemTooltip()) {
                ImGui::TextUnformatted("Model forced by Cartridge");
                ImGui::EndTooltip();
            }
        }
    }
}

void DrawActualIPS(const Backend::IEmulatorBackend* backend, const EmulationState& emulation) {
    const auto stats = backend != nullptr ? backend->GetRuntimeStats() : Core::RuntimeStats{};
    const uint64_t displayedRate = emulation.cycleAccurate
                                       ? stats.cyclesPerSecond
                                       : stats.instructionsPerSecond;
    const char* unitM = emulation.cycleAccurate ? "MHz" : "MIPS";
    const char* unitK = emulation.cycleAccurate ? "KHz" : "KIPS";
    const char* unitH = emulation.cycleAccurate ? "Hz" : "IPS";
    const auto targetRate = backend != nullptr ? static_cast<uint64_t>(backend->GetTargetIPS()) : 1000000ULL;
    const bool isLate = backend != nullptr && backend->IsRunning() && !backend->IsPaused() &&
                        (displayedRate < static_cast<uint64_t>(static_cast<double>(targetRate) * 0.95));
    ImGui::PushStyleColor(ImGuiCol_Text, isLate ? Theme::RecActive : Theme::AccentPrimary);
    if (displayedRate >= 1000000) {
        ImGui::Text("Sim: %.2f %s", static_cast<double>(displayedRate) / 1000000.0, unitM);
    } else if (displayedRate >= 1000) {
        ImGui::Text("Sim: %.2f %s", static_cast<double>(displayedRate) / 1000.0, unitK);
    } else {
        ImGui::Text("Sim: %llu %s", static_cast<unsigned long long>(displayedRate), unitH);
    }
    ImGui::PopStyleColor();

    if (ImGui::IsItemHovered()) {
        if (ImGui::BeginItemTooltip()) {
            const std::string tooltipText = FormatRuntimeStatsTooltip(backend, stats);
            ImGui::TextUnformatted(tooltipText.c_str());
            ImGui::EndTooltip();
        }
    }
}

void DrawVideoOptions(EmulationState& emulation) {
    ImGui::Separator();
    ImGui::TextUnformatted("Video Tracks");
    ImGui::Checkbox("Raw Track", &emulation.recordingSettings.recordRaw);
    ImGui::Checkbox("Processed Track", &emulation.recordingSettings.recordProcessed);

    const bool forcedMKV = emulation.recordingSettings.recordRaw && emulation.recordingSettings.recordProcessed;
    if (forcedMKV) {
        emulation.recordingSettings.format = VideoFormat::MKV;
        ImGui::BeginDisabled(true);
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Format");
    const int format = static_cast<int>(emulation.recordingSettings.format);
    if (ImGui::RadioButton("MKV", format == 0)) {
        emulation.recordingSettings.format = VideoFormat::MKV;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MP4", format == 1)) {
        emulation.recordingSettings.format = VideoFormat::MP4;
    }

    if (forcedMKV) {
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted("Dual track recording requires MKV format.");
            ImGui::EndTooltip();
        }
    }
}

}  // namespace

bool ControlPanel::ConsumeOpenSettingsRequest() noexcept {
    return std::exchange(openSettingsRequested_, false);
}

void ControlPanel::DrawRecordingConfigPopup(EmulationState& emulation, RecordingController& recording) {
    if (!ImGui::BeginPopup("RecordingConfig", ImGuiWindowFlags_NoMove)) {
        return;
    }

    const bool hasFFmpeg = RecordingController::IsFFmpegAvailable();
    RecordingController::NormalizeSettings(emulation.recordingSettings, hasFFmpeg);

    ImGui::TextUnformatted("Recording Mode");

    const int type = static_cast<int>(emulation.recordingSettings.type);
    if (ImGui::RadioButton("Audio", type == 0)) {
        emulation.recordingSettings.type = RecordingType::Audio;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasFFmpeg);
    if (ImGui::RadioButton("Video", type == 1)) {
        emulation.recordingSettings.type = RecordingType::Video;
    }
    if (!hasFFmpeg && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Requires FFmpeg support");
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("SID Window", type == 2)) {
        emulation.recordingSettings.type = RecordingType::SIDWindow;
    }
    if (!hasFFmpeg && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Requires FFmpeg support");
    }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::TextUnformatted("Audio Format");
    if (emulation.recordingSettings.type == RecordingType::Audio) {
        if (ImGui::RadioButton("WAV", emulation.recordingSettings.audioFormat == AudioFormat::WAV)) {
            emulation.recordingSettings.audioFormat = AudioFormat::WAV;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!hasFFmpeg);
        if (ImGui::RadioButton("FLAC", emulation.recordingSettings.audioFormat == AudioFormat::FLAC)) {
            emulation.recordingSettings.audioFormat = AudioFormat::FLAC;
        }
        if (!hasFFmpeg && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Requires FFmpeg support");
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("OPUS", emulation.recordingSettings.audioFormat == AudioFormat::OPUS)) {
            emulation.recordingSettings.audioFormat = AudioFormat::OPUS;
        }
        if (!hasFFmpeg && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Requires FFmpeg support");
        }
        ImGui::EndDisabled();
    } else {
        if (emulation.recordingSettings.audioFormat == AudioFormat::WAV) {
            emulation.recordingSettings.audioFormat = AudioFormat::FLAC;
        }
        if (ImGui::RadioButton("FLAC", emulation.recordingSettings.audioFormat == AudioFormat::FLAC)) {
            emulation.recordingSettings.audioFormat = AudioFormat::FLAC;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("OPUS", emulation.recordingSettings.audioFormat == AudioFormat::OPUS)) {
            emulation.recordingSettings.audioFormat = AudioFormat::OPUS;
        }
    }

    if (emulation.recordingSettings.type == RecordingType::Video) {
        DrawVideoOptions(emulation);
    }
    RecordingController::NormalizeSettings(emulation.recordingSettings, hasFFmpeg);

    bool canStart = true;
    if (emulation.recordingSettings.type == RecordingType::Video) {
        canStart = emulation.recordingSettings.recordRaw || emulation.recordingSettings.recordProcessed;
    }

    if (!canStart) {
        ImGui::BeginDisabled(true);
    }

    ImGui::Separator();
    if (ImGui::Button("Start Recording", ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
        if (emulation.recordingSettings.type == RecordingType::Audio &&
            emulation.recordingSettings.audioFormat == AudioFormat::WAV) {
            Frontend::Platform::FileDialogRequest req{
                .key = "RecordSIDDlgKey",
                .title = "Save Audio Recording",
                .nativeFilters = ".wav",
                .webAccept = ".wav",
                .defaultPath = ".",
                .showOverwriteConfirmation = true,
            };
            Frontend::Platform::SaveFile(req, [this, &recording](const std::string& filePath) {
                recording.StartAudioRecording(latestBackend_, filePath);
            });
        } else {
            const char* ext = ".mkv";
            const char* title = "Save Video Recording";
            if (emulation.recordingSettings.type == RecordingType::Audio) {
                ext = (emulation.recordingSettings.audioFormat == AudioFormat::FLAC) ? ".flac" : ".opus";
                title = "Save Audio Recording";
            } else if (emulation.recordingSettings.format == VideoFormat::MP4) {
                ext = ".mp4";
            }
            Frontend::Platform::FileDialogRequest req{
                .key = "RecordVideoDlgKey",
                .title = title,
                .nativeFilters = ext,
                .webAccept = ext,
                .defaultPath = ".",
                .showOverwriteConfirmation = true,
            };
            Frontend::Platform::SaveFile(req, [&recording, &emulation](const std::string& filePath) {
                recording.StartMediaRecording(emulation, filePath);
            });
        }
        ImGui::CloseCurrentPopup();
    }

    if (!canStart) {
        ImGui::EndDisabled();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (!canStart) {
            ImGui::TextUnformatted("Select at least one video track to record.");
        } else {
            ImGui::TextUnformatted("Start recording to file with current settings.");
        }
        ImGui::EndTooltip();
    }

    ImGui::EndPopup();
}

void ControlPanel::DrawRecordingControls(Backend::IEmulatorBackend* backend,
                                         const ROMState& rom,
                                         EmulationState& emulation,
                                         RecordingController& recording) {
    const bool isRecording = emulation.isRecordingVideo || (backend != nullptr && backend->GetSID().IsRecording());

    ImGui::BeginDisabled(!rom.loaded);

    if (isRecording) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::RecActive);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::RecIdle);
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderSubtle);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    }

    const bool supportsRecording = Frontend::Platform::SupportsLocalRecording();
    ImGui::BeginDisabled(!supportsRecording);
    if (ImGui::Button(isRecording ? "STOP REC" : "REC")) {
        if (isRecording) {
            emulation.isRecordingVideo = false;
            if (backend != nullptr && backend->GetSID().IsRecording()) {
                backend->GetSID().StopRecording();
            }
        } else {
            ImGui::OpenPopup("RecordingConfig");
        }
    }
    ImGui::EndDisabled();

    if (isRecording) {
        ImGui::PopStyleColor();
    } else {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (!supportsRecording) {
            ImGui::TextUnformatted("Recording is only supported in local builds.");
        } else if (!rom.loaded) {
            ImGui::TextUnformatted("Load a ROM to enable recording.");
        } else if (isRecording) {
            ImGui::TextUnformatted("Stop active recording.");
        } else {
            ImGui::TextUnformatted("Configure and start audio/video recording.");
        }
        ImGui::EndTooltip();
    }

    DrawRecordingConfigPopup(emulation, recording);

    ImGui::EndDisabled();
}

void ControlPanel::DrawPlaybackControls(Backend::IEmulatorBackend* backend,
                                        const ROMState& rom,
                                        EmulationState& emulation,
                                        const ScriptState& script,
                                        RecordingController& recording) {
    const bool isHalted = backend != nullptr && backend->IsHalted();
    ImGui::BeginDisabled((!rom.loaded && !script.loaded) || isHalted || backend == nullptr);
    const bool isPaused = backend == nullptr || backend->IsPaused();
    if (isPaused) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::RunBg);
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::AccentActive);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    }
    if (ImGui::Button(isPaused ? "Run" : "Pause")) {
        if (backend != nullptr) {
            if (isPaused) {
                backend->Resume();
            } else {
                backend->Pause();
            }
        }
    }
    if (isPaused) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (isHalted) {
            ImGui::TextUnformatted("CPU is halted. Reset system to run.");
        } else if (!rom.loaded && !script.loaded) {
            ImGui::TextUnformatted("Load a ROM or script to start execution.");
        } else if (isPaused) {
            ImGui::TextUnformatted("Resume CPU execution.");
        } else {
            ImGui::TextUnformatted("Pause CPU execution.");
        }
        ImGui::EndTooltip();
    }
    ImGui::SameLine();
    const bool stepDisabled = backend == nullptr || !backend->IsPaused() || isHalted;
    ImGui::BeginDisabled(stepDisabled);
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    if (ImGui::Button("Step")) {
        if (backend != nullptr) {
            backend->Step();
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (isHalted) {
            ImGui::TextUnformatted("CPU is halted. Reset system to step.");
        } else if (!rom.loaded && !script.loaded) {
            ImGui::TextUnformatted("Load a ROM or script to step.");
        } else if (backend != nullptr && !backend->IsPaused()) {
            ImGui::TextUnformatted("Emulator must be paused to use Step.");
        } else {
            ImGui::TextUnformatted("Execute a single CPU instruction.");
        }
        ImGui::EndTooltip();
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool canRewind =
        backend != nullptr && backend->CanRewind() && backend->IsRunning() && backend->IsPaused();
    ImGui::BeginDisabled(!canRewind);
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    if (ImGui::Button("Rewind")) {
        if (backend != nullptr) {
            backend->Rewind();
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (backend == nullptr || !backend->IsRunning()) {
            ImGui::TextUnformatted("Rewind unavailable: Emulation has not started.");
        } else if (!backend->IsPaused()) {
            ImGui::TextUnformatted("Rewind unavailable: Emulator must be paused.");
        } else if (!backend->CanRewind()) {
            ImGui::TextUnformatted("Rewind unavailable: No execution history available.");
        } else {
            ImGui::TextUnformatted("Rewind emulation to previous instruction / frame state.");
        }
        ImGui::EndTooltip();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    DrawRecordingControls(backend, rom, emulation, recording);
}

void ControlPanel::DrawButtonBar(Backend::IEmulatorBackend* backend,
                                 const ROMState& rom,
                                 EmulationState& emulation,
                                 const ScriptState& script,
                                 RomCartridgeController& romCartridge,
                                 RecordingController& recording,
                                 float uiScale) {
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    if (ImGui::Button("Settings")) {
        openSettingsRequested_ = true;
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Open settings and debug menu.");
        ImGui::EndTooltip();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        romCartridge.PromptOrExecuteCartridgeAction(Control::PendingCartridgeAction::Reset);
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Reset CPU, memory, and emulation state.");
        ImGui::EndTooltip();
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    ImGui::SameLine();
    DrawPlaybackControls(backend, rom, emulation, script, recording);

    ImGui::SameLine();
    DrawAudioVideoControls(backend, emulation, uiScale);
}

void ControlPanel::DrawTargetIPS(Backend::IEmulatorBackend* backend, EmulationState& emulation, float uiScale) {
    if (emulation.instructionsPerFrame != lastIPS_) {
        lastIPS_ = emulation.instructionsPerFrame;
        const double mult = (currentUnit_ == 0) ? 1'000'000.0 : (currentUnit_ == 1 ? 1'000.0 : 1.0);
        displayValue_ = static_cast<double>(lastIPS_) / mult;
    }

    const Core::Cartridge* cart = backend != nullptr ? &backend->GetCartridge() : nullptr;
    const bool ipsOverridden = cart != nullptr && cart->config.targetIPS.has_value();
    ImGui::BeginDisabled(ipsOverridden || backend == nullptr);

    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
    ImGui::TextUnformatted("Target:");
    ImGui::PopStyleColor();
    ImGui::SameLine();

    ImGui::SetNextItemWidth(80.0F * uiScale);
    if (ImGui::InputDouble("##TargetFreq", &displayValue_, 0.0, 0.0, "%g")) {
        if (displayValue_ > 0.0) {
            while (displayValue_ >= 1000.0 && currentUnit_ > 0) {
                displayValue_ /= 1000.0;
                currentUnit_--;
            }
            while (displayValue_ < 1.0 && currentUnit_ < 2) {
                displayValue_ *= 1000.0;
                currentUnit_++;
            }
        }
        const double mult = (currentUnit_ == 0) ? 1'000'000.0 : (currentUnit_ == 1 ? 1'000.0 : 1.0);
        const int newIPS = std::max(1, static_cast<int>(std::round(displayValue_ * mult)));
        emulation.instructionsPerFrame = newIPS;
        if (backend != nullptr) {
            backend->SetTargetIPS(newIPS);
        }
        lastIPS_ = newIPS;
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(95.0F * uiScale);
    const char* unitsHz[] = {"MHz", "KHz", "Hz"};
    const char* unitsIPS[] = {"MIPS", "KIPS", "IPS"};
    const char** units = emulation.cycleAccurate ? unitsHz : unitsIPS;
    const int prevUnit = currentUnit_;
    if (ImGui::Combo("##TargetUnit", &currentUnit_, units, 3)) {
        if (currentUnit_ != prevUnit) {
            const double prevMult = (prevUnit == 0) ? 1'000'000.0 : (prevUnit == 1 ? 1'000.0 : 1.0);
            const double newMult = (currentUnit_ == 0) ? 1'000'000.0 : (currentUnit_ == 1 ? 1'000.0 : 1.0);
            displayValue_ = (displayValue_ * prevMult) / newMult;
        }
    }

    ImGui::EndDisabled();
    if (ipsOverridden && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (ImGui::BeginItemTooltip()) {
            ImGui::TextUnformatted("Managed by Cartridge");
            ImGui::EndTooltip();
        }
    }
}

void ControlPanel::DrawIPSSection(Backend::IEmulatorBackend* backend, EmulationState& emulation, float uiScale) {
    DrawTargetIPS(backend, emulation, uiScale);

    ImGui::SameLine(0.0F, 14.0F);
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

    ImGui::SameLine(0.0F, 14.0F);
    ImGui::AlignTextToFramePadding();
    DrawActualIPS(backend, emulation);
}

void ControlPanel::Draw(Backend::IEmulatorBackend* backend,
                        ROMState& rom,
                        EmulationState& emulation,
                        const ScriptState& script,
                        RomCartridgeController& romCartridge,
                        RecordingController& recording,
                        const RenderState& render,
                        const WindowSlot& slot) {
    latestBackend_ = backend;

    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(12.0F * render.uiScale, 10.0F * render.uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0F * render.uiScale, 6.0F * render.uiScale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0F * render.uiScale, 5.0F * render.uiScale));
    ImGui::Begin("Control", nullptr, slot.flags);

    DrawButtonBar(backend, rom, emulation, script, romCartridge, recording, render.uiScale);

    const Hardware::CPU* cpu = backend != nullptr ? &backend->GetCPU() : nullptr;

    if (slot.pinBottomContent) {
        const float y1 = ImGui::GetCursorPosY();
        const float kRegHeight = ImGui::GetFrameHeight();
        const float regPosY = ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y - kRegHeight;
        const float sep2PosY = regPosY - ImGui::GetStyle().ItemSpacing.y - 4.0F;
        const float midSpace = sep2PosY - y1;
        const float extraSpace = midSpace - (ImGui::GetFrameHeight() + 1.0F);
        const float gap = std::max(4.0F, extraSpace / 3.0F);

        const float sep1PosY = y1 + gap;
        ImGui::SetCursorPosY(sep1PosY);
        ImGui::Separator();

        ImGui::SetCursorPosY(sep1PosY + 1.0F + gap);
        DrawIPSSection(backend, emulation, render.uiScale);

        ImGui::SetCursorPosY(sep2PosY);
        ImGui::Separator();

        ImGui::SetCursorPosY(regPosY);
        DrawRegistersSection(cpu, render.uiScale);
        ImGui::Dummy(ImVec2(0.0F, 0.0F));
    } else {
        ImGui::Separator();
        DrawIPSSection(backend, emulation, render.uiScale);
        ImGui::Separator();
        DrawRegistersSection(cpu, render.uiScale);
    }

    ImGui::End();
    ImGui::PopStyleVar(3);
}

}  // namespace GUI
