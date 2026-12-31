#include "Frontend/GUI/ControlWindow.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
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
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/RegistersWindow.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Hardware/Core/HardwareConstants.h"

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

void DrawPlaybackButtons(Backend::IEmulatorBackend* backend,
                         const ROMState& rom,
                         const ScriptState& script,
                         WrappingRow& row) {
    const bool isHalted = backend != nullptr && backend->IsHalted();
    ImGui::BeginDisabled((!rom.loaded && !script.loaded) || isHalted || backend == nullptr);
    const bool isPaused = backend == nullptr || backend->IsPaused();
    const char* runLabel = isPaused ? "Run" : "Pause";
    row.PlaceNext(CalcButtonWidth(runLabel));
    if (isPaused) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::RunBg);
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::AccentActive);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    }
    if (ImGui::Button(runLabel)) {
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
    ShowHoveredTooltip(isHalted ? "CPU is halted. Reset system to run."
                       : ((!rom.loaded && !script.loaded) ? "Load a ROM or script to start execution."
                       : (isPaused ? "Resume CPU execution." : "Pause CPU execution.")),
                       ImGuiHoveredFlags_AllowWhenDisabled);
    row.PlaceNext(CalcButtonWidth("Step"));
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
    ShowHoveredTooltip(isHalted ? "CPU is halted. Reset system to step."
                       : ((!rom.loaded && !script.loaded) ? "Load a ROM or script to step."
                       : ((backend != nullptr && !backend->IsPaused()) ? "Emulator must be paused to use Step."
                                                                       : "Execute a single CPU instruction.")),
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    row.PlaceNext(CalcButtonWidth("Rewind"));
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
    ShowHoveredTooltip((backend == nullptr || !backend->IsRunning()) ? "Rewind unavailable: Emulation has not started."
                       : (!backend->IsPaused() ? "Rewind unavailable: Emulator must be paused."
                       : (!backend->CanRewind() ? "Rewind unavailable: No execution history available."
                                                : "Rewind emulation to previous instruction / frame state.")),
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
}

float CalcCheckboxWidth(const char* label) {
    return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
}

void DrawAudioVideoControls(Backend::IEmulatorBackend* backend,
                            EmulationState& emulation,
                            float uiScale,
                            WrappingRow& row) {
    const Core::Cartridge* cart = backend != nullptr ? &backend->GetCartridge() : nullptr;
    const bool gpuOverridden = cart != nullptr && cart->config.gpuEnabled.has_value();
    row.PlaceNext(CalcCheckboxWidth("GPU"));
    ImGui::BeginDisabled(gpuOverridden || backend == nullptr);
    if (ImGui::Checkbox("GPU", &emulation.gpuEnabled)) {
        if (backend != nullptr) {
            backend->SetGPUEnabled(emulation.gpuEnabled);
        }
    }
    ImGui::EndDisabled();
    ShowHoveredTooltip(gpuOverridden ? "Managed by Cartridge"
                                     : "Enable/Disable Graphics Processing Unit (GPU)",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    bool soundEnabled = backend != nullptr ? backend->GetSID().IsSoundEnabled() : true;
    const bool sidOverridden = cart != nullptr && cart->config.sidEnabled.has_value();
    row.PlaceNext(CalcCheckboxWidth("SID"));
    ImGui::BeginDisabled(sidOverridden || backend == nullptr);
    if (ImGui::Checkbox("SID", &soundEnabled)) {
        if (backend != nullptr) {
            backend->GetSID().EnableSound(soundEnabled);
        }
    }
    ImGui::EndDisabled();
    ShowHoveredTooltip(sidOverridden ? "Managed by Cartridge"
                                     : "Enable/Disable Sound Interface Device (SID)",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    if (soundEnabled) {
        const bool sidModelOverridden = cart != nullptr && cart->config.sidModel.has_value();
        const float comboWidth = 150.0F * uiScale;
        row.PlaceNext(comboWidth);
        ImGui::BeginDisabled(sidModelOverridden || backend == nullptr);
        ImGui::PushItemWidth(comboWidth);
        Hardware::SIDModel sidModel =
            backend != nullptr ? backend->GetSID().GetModel() : Hardware::SIDModel::MOS8580;
        if (DrawSidModelCombo("##SIDModel", sidModel) && backend != nullptr) {
            backend->GetSID().SetModel(sidModel);
        }
        ImGui::PopItemWidth();
        ImGui::EndDisabled();
        if (sidModelOverridden) {
            ShowHoveredTooltip("Model forced by Cartridge", ImGuiHoveredFlags_AllowWhenDisabled);
        }
    }
}

void DrawActualIPS(const Backend::IEmulatorBackend* backend, const EmulationState& emulation) {
    const auto stats = backend != nullptr ? backend->GetRuntimeStats() : Core::RuntimeStats{};
    const uint64_t displayedRate = emulation.cycleAccurate
                                       ? stats.cyclesPerSecond
                                       : stats.instructionsPerSecond;
    const auto targetRate = backend != nullptr ? static_cast<uint64_t>(backend->GetTargetIPS())
                                               : static_cast<uint64_t>(Hardware::kDefaultCpuClockHz);
    const bool isLate = backend != nullptr && backend->IsRunning() && !backend->IsPaused() &&
                        (displayedRate < static_cast<uint64_t>(static_cast<double>(targetRate) * 0.95));
    ImGui::PushStyleColor(ImGuiCol_Text, isLate ? Theme::RecActive : Theme::AccentPrimary);
    if (emulation.cycleAccurate) {
        std::array<char, 32> freqBuf{};
        const std::string_view freqStr = FormatFrequencyHz(static_cast<double>(displayedRate), freqBuf);
        ImGui::Text("Sim: %.*s", static_cast<int>(freqStr.size()), freqStr.data());
    } else if (displayedRate >= 1000000) {
        ImGui::Text("Sim: %.2f MIPS", static_cast<double>(displayedRate) / 1000000.0);
    } else if (displayedRate >= 1000) {
        ImGui::Text("Sim: %.2f KIPS", static_cast<double>(displayedRate) / 1000.0);
    } else {
        ImGui::Text("Sim: %llu IPS", static_cast<unsigned long long>(displayedRate));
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
        ShowHoveredTooltip("Dual track recording requires MKV format.", ImGuiHoveredFlags_AllowWhenDisabled);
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
    ShowHoveredTooltip(canStart ? "Start recording to file with current settings."
                                : "Select at least one video track to record.",
                       ImGuiHoveredFlags_AllowWhenDisabled);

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

    ShowHoveredTooltip(!supportsRecording ? "Recording is only supported in local builds."
                       : (!rom.loaded     ? "Load a ROM to enable recording."
                       : (isRecording     ? "Stop active recording."
                                          : "Configure and start audio/video recording.")),
                       ImGuiHoveredFlags_AllowWhenDisabled);

    DrawRecordingConfigPopup(emulation, recording);

    ImGui::EndDisabled();
}

void ControlPanel::DrawPlaybackControls(Backend::IEmulatorBackend* backend,
                                        const ROMState& rom,
                                        EmulationState& emulation,
                                        const ScriptState& script,
                                        RecordingController& recording) {
    WrappingRow row;
    DrawPlaybackButtons(backend, rom, script, row);
    const bool isRecording = emulation.isRecordingVideo || (backend != nullptr && backend->GetSID().IsRecording());
    row.PlaceNext(CalcButtonWidth(isRecording ? "STOP REC" : "REC"));
    DrawRecordingControls(backend, rom, emulation, recording);
}

void ControlPanel::DrawButtonBar(Backend::IEmulatorBackend* backend,
                                 const ROMState& rom,
                                 EmulationState& emulation,
                                 const ScriptState& script,
                                 RomCartridgeController& romCartridge,
                                 RecordingController& recording,
                                 float uiScale) {
    WrappingRow row;
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderSubtle);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    row.PlaceNext(CalcButtonWidth("Settings"));
    if (ImGui::Button("Settings")) {
        openSettingsRequested_ = true;
    }
    ShowHoveredTooltip("Open settings and debug menu.", ImGuiHoveredFlags_AllowWhenDisabled);
    row.PlaceNext(CalcButtonWidth("Reset"));
    if (ImGui::Button("Reset")) {
        romCartridge.PromptOrExecuteCartridgeAction(Control::PendingCartridgeAction::Reset);
    }
    ShowHoveredTooltip("Reset CPU, memory, and emulation state.", ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    DrawPlaybackButtons(backend, rom, script, row);
    const bool isRecording = emulation.isRecordingVideo || (backend != nullptr && backend->GetSID().IsRecording());
    row.PlaceNext(CalcButtonWidth(isRecording ? "STOP REC" : "REC"));
    DrawRecordingControls(backend, rom, emulation, recording);
    DrawAudioVideoControls(backend, emulation, uiScale, row);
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
    if (ipsOverridden) {
        ShowHoveredTooltip("Managed by Cartridge", ImGuiHoveredFlags_AllowWhenDisabled);
    }
}

void ControlPanel::DrawIPSSection(Backend::IEmulatorBackend* backend, EmulationState& emulation, float uiScale) {
    DrawTargetIPS(backend, emulation, uiScale);

    ImGui::SameLine(0.0F, 14.0F * uiScale);
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

    ImGui::SameLine(0.0F, 14.0F * uiScale);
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
        const float minGap = 4.0F * render.uiScale;
        const float regPosY = ImGui::GetWindowHeight() - ImGui::GetStyle().WindowPadding.y - kRegHeight;
        const float sep2PosY = regPosY - ImGui::GetStyle().ItemSpacing.y - minGap;
        const float midSpace = sep2PosY - y1;
        const float extraSpace = midSpace - (ImGui::GetFrameHeight() + 1.0F);
        if (extraSpace >= minGap * 2.0F) {
            const float gap = std::max(minGap, extraSpace / 3.0F);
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
