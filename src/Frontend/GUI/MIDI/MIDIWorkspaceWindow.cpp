#include "Frontend/GUI/MIDI/MIDIWorkspaceWindow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/GUI/MIDI/MIDICompilerPipeline.h"
#include "Frontend/GUI/MIDI/MIDIFile.h"
#include "Frontend/GUI/MIDI/MIDISoundBank.h"
#include "Frontend/GUI/MIDI/MIDIVoiceAllocator.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformCapabilities.h"

namespace GUI {

namespace {

void DrawColoredText(const ImVec4& color, std::string_view text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopStyleColor();
}

void ShowTextTooltip(std::string_view text) {
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
        ImGui::EndTooltip();
    }
}

[[nodiscard]] Hardware::SIDModel GetChipModel(const Control::AppState& state) {
    return state.backend ? state.backend->GetSID().GetModel() : Hardware::SIDModel::MOS8580;
}

[[nodiscard]] const char* GetRoleBadgeText(MIDI::MIDITrackRole role) {
    switch (role) {
        case MIDI::MIDITrackRole::Melody:
            return "MELODY";
        case MIDI::MIDITrackRole::Bass:
            return "BASS";
        case MIDI::MIDITrackRole::Percussion:
            return "DRUMS";
        case MIDI::MIDITrackRole::Harmony:
        case MIDI::MIDITrackRole::Auto:
        default:
            return "HARMONY";
    }
}

[[nodiscard]] MIDI::MIDITrackRole ResolveTrackEffectiveRole(const MIDI::MIDIProject& project,
                                                            const MIDI::MIDITrack& track) {
    int mainCh = -1;
    int bassCh = -1;
    MIDI::MIDIVoiceAllocator::DetectProjectChannels(project, mainCh, bassCh);
    const auto roleHint = track.isMainTrack ? MIDI::MIDITrackRole::Melody : track.role;
    return MIDI::MIDIVoiceAllocator::ResolveTrackRole(roleHint, track.channel, mainCh, bassCh);
}

}  // namespace

MIDIWorkspacePanel::MIDIWorkspacePanel() {
    session_.SetLoopRegionCallback([this](double startBeats, double endBeats) {
        audioEngine_.SetLoopRegion(startBeats, endBeats);
    });
}

void MIDIWorkspacePanel::EnsureInitialized(Control::AppState& state) {
    if (initialized_) {
        return;
    }
    MIDI::MIDISoundBank::EnsureLoaded();
    session_.InitDefaultProject(GetChipModel(state));
    initialized_ = true;
}

void MIDIWorkspacePanel::OpenFile(Control::AppState& state, const std::string& filePath) {
    EnsureInitialized(state);
    audioEngine_.Stop(state.backend.get());

    if (session_.LoadFromFile(filePath, GetChipModel(state))) {
        pianoRollController_.ResetInitialScroll();
        state.ide.currentFilePath = filePath;
    }
}

bool MIDIWorkspacePanel::IsAudioActive() const noexcept {
    return audioEngine_.IsActive();
}

void MIDIWorkspacePanel::DrawTopRowModeAndFileBar(Control::AppState& state) {
    DrawColoredText(Theme::AccentPrimary, "MODE:");
    ImGui::SameLine();
    if (ImGui::RadioButton("C", state.ide.mode == Control::IDEMode::C)) {
        audioEngine_.Stop(state.backend.get());
        state.ide.mode = Control::IDEMode::C;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("ASM", state.ide.mode == Control::IDEMode::ASM)) {
        audioEngine_.Stop(state.backend.get());
        state.ide.mode = Control::IDEMode::ASM;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MicroDOS (C)", state.ide.mode == Control::IDEMode::MicroDOS)) {
        audioEngine_.Stop(state.backend.get());
        state.ide.mode = Control::IDEMode::MicroDOS;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MIDI", state.ide.mode == Control::IDEMode::MIDI)) {
        state.ide.mode = Control::IDEMode::MIDI;
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();

    if (ImGui::SmallButton("New")) {
        audioEngine_.Stop(state.backend.get());
        session_.InitDefaultProject(GetChipModel(state));
    }
    ShowTextTooltip("Create a new default 3-track SID MIDI project (Lead, Bass, Drums)");

    ImGui::SameLine();
    if (ImGui::SmallButton("Open .mid")) {
        presetRepository_.RequestOpenMidi([this, &state](const Frontend::Platform::PickedFile& picked) {
            if (picked.isInMemory || !picked.bytes.empty()) {
                EnsureInitialized(state);
                audioEngine_.Stop(state.backend.get());
                if (session_.LoadFromBytes(picked.bytes, picked.pathOrName, GetChipModel(state))) {
                    pianoRollController_.ResetInitialScroll();
                    state.ide.currentFilePath = picked.pathOrName;
                }
            } else if (!picked.pathOrName.empty()) {
                OpenFile(state, picked.pathOrName);
            }
        });
    }

    ImGui::SameLine();
    if (ImGui::SmallButton("Preset MIDIs")) {
        presetRepository_.ScanPresets(true);
        ImGui::OpenPopup("MIDI_PresetsPopup");
    }
    if (ImGui::BeginPopup("MIDI_PresetsPopup")) {
        DrawColoredText(Theme::AccentPrimary, "Bundled Songs (assets/midi/):");
        ImGui::Separator();
        const auto& presetFiles = presetRepository_.GetPresetFiles();
        if (presetFiles.empty()) {
            ImGui::TextDisabled("No .mid files found in assets/midi/");
        } else {
            for (const auto& path : presetFiles) {
                const std::string filename = std::filesystem::path(path).filename().string();
                if (ImGui::Selectable(filename.c_str())) {
                    OpenFile(state, path);
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    if (ImGui::SmallButton("Save")) {
        if (!Frontend::Platform::SupportsLocalFilesystem()) {
            const std::string downloaded = presetRepository_.DownloadMidi(session_.GetProject());
            session_.SetStatusLog("Downloaded MIDI: " + downloaded);
        } else if (session_.GetProject().filePath.empty()) {
            presetRepository_.RequestSaveMidiPath(session_.GetProject().filePath, [this](const std::string& path) {
                session_.SaveToFile(path);
            });
        } else {
            session_.SaveToFile(session_.GetProject().filePath);
        }
    }

    if (Frontend::Platform::SupportsLocalFilesystem()) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Save As")) {
            presetRepository_.RequestSaveMidiPath(session_.GetProject().filePath, [this](const std::string& path) {
                session_.SaveToFile(path);
            });
        }
    }

    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, Theme::RecIdle);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::RecActive);
    if (ImGui::SmallButton("Close IDE")) {
        audioEngine_.Stop(state.backend.get());
        state.ide.open = false;
    }
    ImGui::PopStyleColor(2);
}

void MIDIWorkspacePanel::DrawSecondRowTransportAndPipelineBar(Control::AppState& state,
                                                               Control::SessionController& session) {
    auto& project = session_.GetProject();
    const bool isPlaying = audioEngine_.IsPlaying();
    if (isPlaying) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImColor(Theme::LcdPetroleumBg).Value);
        if (ImGui::SmallButton("|| Pause")) {
            audioEngine_.Pause(state.backend.get());
        }
        ImGui::PopStyleColor(2);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::RunBg);
        if (ImGui::SmallButton("> Play")) {
            audioEngine_.Play(state.backend.get(), project);
        }
        ImGui::PopStyleColor();
    }
    ShowTextTooltip("Play / Pause live SID sequencer (Shortcut: Space)");

    ImGui::SameLine();
    if (ImGui::SmallButton("[] Stop")) {
        audioEngine_.Stop(state.backend.get());
    }

    ImGui::SameLine();
    bool loop = audioEngine_.IsLoopEnabled();
    if (ImGui::Checkbox("Loop", &loop)) {
        audioEngine_.SetLoopEnabled(loop);
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(58.0F * state.render.uiScale);
    auto bpmFloat = static_cast<float>(project.bpm);
    if (ImGui::DragFloat("BPM", &bpmFloat, 0.5F, 20.0F, 300.0F, "%.0f")) {
        project.bpm = static_cast<double>(std::clamp(bpmFloat, 20.0F, 300.0F));
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(64.0F * state.render.uiScale);
    static constexpr std::array<const char*, 5> SNAP_LABELS = {"1/4", "1/8", "1/16", "1/32", "Free"};
    static constexpr std::array<double, 5> SNAP_VALUES = {1.0, 0.5, 0.25, 0.125, 0.0};
    int currentSnapIdx = 2;
    const double currentSnap = pianoRollController_.GetSnapBeats();
    for (std::size_t idx = 0; idx < SNAP_VALUES.size(); ++idx) {
        if (std::abs(currentSnap - SNAP_VALUES.at(idx)) < 1e-4) {
            currentSnapIdx = static_cast<int>(idx);
            break;
        }
    }
    if (ImGui::Combo("Snap", &currentSnapIdx, SNAP_LABELS.data(), static_cast<int>(SNAP_LABELS.size()))) {
        pianoRollController_.SetSnapBeats(SNAP_VALUES.at(static_cast<std::size_t>(currentSnapIdx)));
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(74.0F * state.render.uiScale);
    int chipIdx = (GetChipModel(state) == Hardware::SIDModel::MOS6581) ? 0 : 1;
    static constexpr std::array<const char*, 2> CHIP_LABELS = {"6581", "8580"};
    if (ImGui::Combo("##ChipModel", &chipIdx, CHIP_LABELS.data(), static_cast<int>(CHIP_LABELS.size()))) {
        const auto newModel = (chipIdx == 0) ? Hardware::SIDModel::MOS6581 : Hardware::SIDModel::MOS8580;
        if (state.backend) {
            state.backend->GetSID().SetModel(newModel);
        }
        session_.RecomputeAllocation(newModel);
    }
    ShowTextTooltip("Target SID Chip Model (6581 Warm Analog vs 8580 Crisp Clean Mixed Waveforms)");

    ImGui::SameLine();
    const bool isNtsc = audioEngine_.IsNTSC();
    if (ImGui::SmallButton(isNtsc ? "NTSC" : "PAL")) {
        audioEngine_.SetNTSC(!isNtsc);
    }
    ShowTextTooltip("Toggle SID Clock Standard (NTSC 1.000 MHz / PAL 985.248 kHz)");

    if (Frontend::Platform::SupportsIDE()) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImColor(Theme::LcdPetroleumBg).Value);
        if (ImGui::SmallButton("Compile & Run ROM")) {
            MIDI::MIDICompilerPipeline::HandleCompileAndRunROM(session_, audioEngine_, session);
        }
        ImGui::PopStyleColor(2);
        ShowTextTooltip("Convert MIDI via audio_to_sid.py + midi-to-bin.sh (--main-track) and run on 65C02 Simulator");

        ImGui::SameLine();
        if (ImGui::SmallButton("Export .bin/.sid")) {
            presetRepository_.RequestExportCompiledPath([this, &state](const std::string& targetPath) {
                const bool wantSid = targetPath.ends_with(".sid");
                std::vector<std::uint8_t> compiledBytes;
                std::string builtPath;
                if (MIDI::MIDICompilerPipeline::CompileMIDIProjectToBinary(
                        session_, state, audioEngine_.IsNTSC(), wantSid, compiledBytes, builtPath)) {
                    std::string err;
                    if (presetRepository_.WriteBinaryFile(targetPath, compiledBytes, err)) {
                        session_.SetStatusLog(std::format("Exported {} bytes to {}", compiledBytes.size(), targetPath));
                    } else {
                        session_.SetStatusLog(err);
                    }
                }
            });
        }
        ShowTextTooltip("Export standalone 65C02 ROM (.bin) or MicroDOS SDZ v2 stream (.sid)");
    }
}

void MIDIWorkspacePanel::DrawTrackListPanel(Control::AppState& state, float width, float height) {
    if (!ImGui::BeginChild("##MIDITrackList", ImVec2(width, height), true)) {
        ImGui::EndChild();
        return;
    }

    auto& project = session_.GetProject();
    const Hardware::SIDModel chipModel = GetChipModel(state);

    DrawColoredText(Theme::AccentPrimary, "TRACKS & MAIN ROLE");
    ImGui::SameLine();
    if (ImGui::SmallButton("+ Track")) {
        session_.AddTrack(chipModel);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(project.tracks.size() <= 1);
    if (ImGui::SmallButton("- Track")) {
        session_.RemoveTrack(chipModel);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!session_.CanUndo());
    if (ImGui::SmallButton("Undo")) {
        session_.PerformUndo(chipModel);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!session_.CanRedo());
    if (ImGui::SmallButton("Redo")) {
        session_.PerformRedo(chipModel);
    }
    ImGui::EndDisabled();

    ImGui::Separator();

    int mainCh = -1;
    int bassCh = -1;
    MIDI::MIDIVoiceAllocator::DetectProjectChannels(project, mainCh, bassCh);

    for (std::size_t idx = 0; idx < project.tracks.size(); ++idx) {
        auto& track = project.tracks.at(idx);
        ImGui::PushID(static_cast<int>(idx));

        const bool isMain = track.isMainTrack;
        if (isMain) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.95F, 0.72F, 0.12F, 0.95F));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.00F, 0.82F, 0.22F, 1.00F));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08F, 0.08F, 0.08F, 1.00F));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::SurfaceHover);
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
        }
        if (ImGui::SmallButton(isMain ? "* Main" : "o Main")) {
            session_.SetMainTrack(idx, chipModel);
        }
        ImGui::PopStyleColor(3);
        ShowTextTooltip(
            "Mark as Pista Principal (Main Melody Track): Gets highest SID voice priority (+2500), Vibrato LFO, and "
            "exports with --main-track to midi-to-bin.sh");

        ImGui::SameLine(0.0F, 3.0F);
        if (track.muted) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85F, 0.20F, 0.20F, 0.9F));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
        }
        if (ImGui::SmallButton("M")) {
            track.muted = !track.muted;
            session_.RecomputeAllocation(chipModel);
        }
        ImGui::PopStyleColor();
        ShowTextTooltip("Mute Track");

        ImGui::SameLine(0.0F, 2.0F);
        if (track.solo) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90F, 0.70F, 0.10F, 0.9F));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
        }
        if (ImGui::SmallButton("S")) {
            track.solo = !track.solo;
            session_.RecomputeAllocation(chipModel);
        }
        ImGui::PopStyleColor();
        ShowTextTooltip("Solo Track");

        ImGui::SameLine(0.0F, 5.0F);
        const auto effRole = MIDI::MIDIVoiceAllocator::ResolveTrackRole(
            track.isMainTrack ? MIDI::MIDITrackRole::Melody : track.role, track.channel, mainCh, bassCh);
        const std::string label =
            std::format("{} [Ch{}|{}] ({})", track.name, track.channel + 1, GetRoleBadgeText(effRole), track.notes.size());
        const bool isSelected = (session_.GetSelectedTrackIndex() == idx);
        if (ImGui::Selectable(label.c_str(), isSelected)) {
            session_.SetSelectedTrackIndex(idx);
        }

        ImGui::PopID();
    }

    ImGui::EndChild();
}

void MIDIWorkspacePanel::DrawTrackInspectorPanel(Control::AppState& state, float width, float height) {
    if (!ImGui::BeginChild("##MIDITrackInspector", ImVec2(width, height), true)) {
        ImGui::EndChild();
        return;
    }

    auto& project = session_.GetProject();
    if (project.tracks.empty()) {
        ImGui::TextDisabled("No tracks in project.");
        ImGui::EndChild();
        return;
    }
    if (session_.GetSelectedTrackIndex() >= project.tracks.size()) {
        session_.SetSelectedTrackIndex(0);
    }

    const std::size_t selectedIdx = session_.GetSelectedTrackIndex();
    auto& track = project.tracks.at(selectedIdx);
    const Hardware::SIDModel chipModel = GetChipModel(state);

    if (lastSyncedTrackIdx_ != selectedIdx || lastSyncedRevision_ != session_.GetProjectRevision()) {
        trackNameBuf_.fill('\0');
        const std::size_t copyLen = std::min(track.name.size(), trackNameBuf_.size() - 1);
        std::copy_n(track.name.data(), copyLen, trackNameBuf_.data());
        lastSyncedTrackIdx_ = selectedIdx;
        lastSyncedRevision_ = session_.GetProjectRevision();
    }

    DrawColoredText(Theme::AccentPrimary, "TRACK & SID INSTRUMENT BANK");
    ImGui::Separator();

    ImGui::SetNextItemWidth(130.0F * state.render.uiScale);
    if (ImGui::InputText("Name", trackNameBuf_.data(), trackNameBuf_.size())) {
        track.name = trackNameBuf_.data();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(65.0F * state.render.uiScale);
    int chanOneBased = track.channel + 1;
    if (ImGui::SliderInt("Ch", &chanOneBased, 1, 16)) {
        track.channel = std::clamp(chanOneBased - 1, 0, 15);
        if (track.channel == 9) {
            track.role = MIDI::MIDITrackRole::Percussion;
            track.isMainTrack = false;
        }
        session_.RecomputeAllocation(chipModel);
    }
    ShowTextTooltip("MIDI Channel (1..16). Channel 10 is GM Percussion / SID Drum Kit.");

    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0F * state.render.uiScale);
    static constexpr std::array<const char*, 5> ROLE_ITEMS = {
        "Auto", "* Main Melody", "Bass", "Harmony", "Percussion (Ch10)"
    };
    int roleIdx = static_cast<int>(track.role);
    if (track.isMainTrack) {
        roleIdx = 1;
    }
    if (ImGui::Combo("Role", &roleIdx, ROLE_ITEMS.data(), static_cast<int>(ROLE_ITEMS.size()))) {
        session_.PushUndoState();
        if (roleIdx == 1) {
            project.SetMainTrack(selectedIdx);
        } else {
            if (track.isMainTrack) {
                track.isMainTrack = false;
            }
            track.role = static_cast<MIDI::MIDITrackRole>(roleIdx);
            if (track.role == MIDI::MIDITrackRole::Percussion) {
                track.channel = 9;
            }
        }
        session_.RecomputeAllocation(chipModel);
    }

    const auto& presets = MIDI::MIDISoundBank::GetMelodicPresets();
    const auto& drumKits = MIDI::MIDISoundBank::GetPercussionKits();
    const auto& waveOpts = MIDI::MIDISoundBank::GetWaveformOptions();
    const auto effRole = ResolveTrackEffectiveRole(project, track);

    if (track.channel != 9) {
        const std::string currentPresetLabel = MIDI::MIDISoundBank::GetProgramName(track.program);
        ImGui::SetNextItemWidth(220.0F * state.render.uiScale);
        if (ImGui::BeginCombo("SID Preset", currentPresetLabel.c_str())) {
            for (const auto& preset : presets) {
                const bool selected = (track.program >= preset.programStart && track.program <= preset.programEnd);
                const std::string itemLabel =
                    std::format("[{:03d}-{:03d}] {} ({})", preset.programStart, preset.programEnd, preset.name,
                                MIDI::MIDISoundBank::FormatWaveformMask(preset.baseParams.waveMask));
                if (ImGui::Selectable(itemLabel.c_str(), selected)) {
                    session_.PushUndoState();
                    track.program = preset.representativeProgram;
                    audioEngine_.TriggerAuditionNote(state.backend.get(), track.channel, track.program, 60, 108,
                                                     track.customWaveOverride, effRole);
                }
            }
            ImGui::EndCombo();
        }
    } else {
        DrawColoredText(ImVec4(0.94F, 0.38F, 0.57F, 1.0F), "Ch 10 Percussion Kit Audition:");
        static constexpr std::array<std::pair<const char*, int>, 6> DRUM_BUTTONS = {{
            {"Kick(36)", 36},
            {"Snare(38)", 38},
            {"CHat(42)", 42},
            {"OHat(46)", 46},
            {"Tom(45)", 45},
            {"Crash(49)", 49}
        }};
        for (std::size_t dIdx = 0; dIdx < DRUM_BUTTONS.size(); ++dIdx) {
            if (dIdx > 0) {
                ImGui::SameLine(0.0F, 4.0F);
            }
            if (ImGui::SmallButton(DRUM_BUTTONS.at(dIdx).first)) {
                audioEngine_.TriggerAuditionNote(state.backend.get(), 9, 0, DRUM_BUTTONS.at(dIdx).second, 115,
                                                 track.customWaveOverride, MIDI::MIDITrackRole::Percussion);
            }
        }
        if (!drumKits.empty() && ImGui::IsItemHovered()) {
            ShowTextTooltip("Click to audition SID noise/pitch-slide drum synthesis");
        }
    }

    std::string currentWaveLabel = "Auto (Instrument Default)";
    for (const auto& opt : waveOpts) {
        if (opt.waveMask == track.customWaveOverride) {
            currentWaveLabel = opt.label;
            break;
        }
    }
    ImGui::SetNextItemWidth(220.0F * state.render.uiScale);
    if (ImGui::BeginCombo("Waveform", currentWaveLabel.c_str())) {
        for (const auto& opt : waveOpts) {
            const bool selected = (opt.waveMask == track.customWaveOverride);
            if (ImGui::Selectable(opt.label.c_str(), selected)) {
                session_.PushUndoState();
                track.customWaveOverride = opt.waveMask;
                const int previewPitch = (track.channel == 9) ? 38 : 60;
                audioEngine_.TriggerAuditionNote(state.backend.get(), track.channel, track.program, previewPitch, 108,
                                                 track.customWaveOverride, effRole);
            }
        }
        ImGui::EndCombo();
    }
    ShowTextTooltip("Select Auto or override with single or mixed SID waveforms (e.g. SAW+PULSE, PULSE+TRI, SAW+TRI)");

    ImGui::SameLine();
    if (ImGui::SmallButton("Audition Patch")) {
        const int previewPitch = (track.channel == 9) ? 36 : 60;
        audioEngine_.TriggerAuditionNote(state.backend.get(), track.channel, track.program, previewPitch, 110,
                                         track.customWaveOverride, effRole);
    }

    const int inspectPitch = (track.channel == 9) ? 38 : 60;
    const auto patch = MIDI::MIDISoundBank::GetInstrumentParams(
        track.program, track.channel, inspectPitch, 100, chipModel, track.customWaveOverride);

    const std::uint8_t attack = (patch.attackDecay >> 4U) & 0x0FU;
    const std::uint8_t decay = patch.attackDecay & 0x0FU;
    const std::uint8_t sustain = (patch.effectiveSustainRelease >> 4U) & 0x0FU;
    const std::uint8_t release = patch.effectiveSustainRelease & 0x0FU;
    const float dutyPct = (static_cast<float>(patch.pulseWidth & 0x0FFFU) / 4095.0F) * 100.0F;

    const std::string waveBadge = MIDI::MIDISoundBank::FormatWaveformMask(patch.waveMask);
    const std::string patchLine = std::format("Wave: [{}]  ADSR: {:X}/{:X}/{:X}/{:X}  PW: 0x{:03X} ({:.1f}%)",
                                              waveBadge, attack, decay, sustain, release, patch.pulseWidth, dutyPct);
    DrawColoredText(Theme::AccentActive, patchLine);

    const auto features = MIDI::MIDISoundBank::FormatFeatureList(patch.features);
    if (!features.empty()) {
        std::string featLine = "FX:";
        for (const auto& feat : features) {
            featLine += " [" + feat + "]";
        }
        DrawColoredText(Theme::TextSecondary, featLine);
    }

    ImGui::EndChild();
}

void MIDIWorkspacePanel::DrawPianoRollToolbar(Control::AppState& state) {
    auto& project = session_.GetProject();
    if (!project.tracks.empty()) {
        if (session_.GetSelectedTrackIndex() >= project.tracks.size()) {
            session_.SetSelectedTrackIndex(0);
        }
        const auto& curTrack = project.tracks.at(session_.GetSelectedTrackIndex());
        ImGui::SetNextItemWidth(165.0F * state.render.uiScale);
        if (ImGui::BeginCombo("##ActiveTrackCombo", curTrack.name.c_str())) {
            for (std::size_t idx = 0; idx < project.tracks.size(); ++idx) {
                const auto& trk = project.tracks.at(idx);
                const std::string item = std::format("{}{} (Ch{})", trk.isMainTrack ? "* " : "", trk.name, trk.channel + 1);
                if (ImGui::Selectable(item.c_str(), idx == session_.GetSelectedTrackIndex())) {
                    session_.SetSelectedTrackIndex(idx);
                }
            }
            ImGui::EndCombo();
        }
    }

    ImGui::SameLine();
    ImGui::Checkbox("Ghost Notes", &pianoRollController_.ShowGhostNotes());

    ImGui::SameLine();
    ImGui::Checkbox("Color by SID Voice (V1/V2/V3)", &pianoRollController_.ColorBySidVoice());

    ImGui::SameLine();
    ImGui::TextUnformatted("Zoom H:");
    ImGui::SameLine(0.0F, 2.0F);
    if (ImGui::SmallButton("-##ZH")) {
        pianoRollController_.ZoomHorizontal(-15.0F);
    }
    ImGui::SameLine(0.0F, 2.0F);
    if (ImGui::SmallButton("+##ZH")) {
        pianoRollController_.ZoomHorizontal(15.0F);
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("Zoom V:");
    ImGui::SameLine(0.0F, 2.0F);
    if (ImGui::SmallButton("-##ZV")) {
        pianoRollController_.ZoomVertical(-2.0F);
    }
    ImGui::SameLine(0.0F, 2.0F);
    if (ImGui::SmallButton("+##ZV")) {
        pianoRollController_.ZoomVertical(2.0F);
    }

    ImGui::SameLine();
    if (ImGui::SmallButton("Clear Track") && session_.GetSelectedTrackIndex() < project.tracks.size()) {
        session_.ClearTrackNotes(session_.GetSelectedTrackIndex(), GetChipModel(state));
    }

    int activeAtPlayhead = 0;
    int culledAtPlayhead = 0;
    const double ph = audioEngine_.GetPlayheadBeats();
    for (const auto& trk : project.tracks) {
        if (trk.muted) {
            continue;
        }
        for (const auto& note : trk.notes) {
            if (ph >= note.startBeat && ph < (note.startBeat + note.durationBeats)) {
                ++activeAtPlayhead;
                if (note.assignedSidVoice < 0) {
                    ++culledAtPlayhead;
                }
            }
        }
    }

    ImGui::SameLine();
    const std::string polyBadge = std::format("SID Voices: {}/3", std::min(3, activeAtPlayhead));
    DrawColoredText(culledAtPlayhead > 0 ? Theme::RecActive : Theme::AccentActive, polyBadge);
    if (culledAtPlayhead > 0) {
        ImGui::SameLine();
        DrawColoredText(Theme::RecActive, std::format("({} culled)", culledAtPlayhead));
    }

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    DrawColoredText(Theme::TextSecondary, session_.GetStatusLog());
}

void MIDIWorkspacePanel::DrawInteractivePianoRollAndVelocity(Control::AppState& state) {
    auto& project = session_.GetProject();
    if (project.tracks.empty()) {
        return;
    }
    if (session_.GetSelectedTrackIndex() >= project.tracks.size()) {
        session_.SetSelectedTrackIndex(0);
    }
    const auto& activeTrack = project.tracks.at(session_.GetSelectedTrackIndex());

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x < 100.0F || avail.y < 100.0F) {
        return;
    }

    const ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
    const auto layout = MIDI::PianoRollLayout::Compute(canvasOrigin, avail, pianoRollController_.GetRowHeight());

    pianoRollController_.EnsureInitialScroll(activeTrack, layout.gridHeight);
    pianoRollController_.ClampScroll(layout.maxScrollY);

    ImGui::InvisibleButton("##PianoRollCanvas", avail,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool canvasHovered = ImGui::IsItemHovered();

    pianoRollController_.HandleWheelAndPan(layout, canvasHovered, ImGui::GetIO());
    pianoRollController_.HandleInteraction(layout, session_, audioEngine_, state.backend.get(), canvasHovered);
    pianoRollRenderer_.Render(ImGui::GetWindowDrawList(), pianoRollController_, layout, project,
                              session_.GetSelectedTrackIndex(), audioEngine_.GetPlayheadBeats());
}

void MIDIWorkspacePanel::HandleKeyboardShortcuts(Control::AppState& state) {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) {
        return;
    }

    const Hardware::SIDModel chipModel = GetChipModel(state);

    if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
        if (audioEngine_.IsPlaying()) {
            audioEngine_.Pause(state.backend.get());
        } else {
            audioEngine_.Play(state.backend.get(), session_.GetProject());
        }
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
        session_.DeleteSelectedNotes(chipModel);
    }

    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
        session_.PerformUndo(chipModel);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) {
        session_.PerformRedo(chipModel);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) {
        session_.CopySelectedNotes();
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
        session_.PasteNotes(audioEngine_.GetPlayheadBeats(), chipModel);
    }
}

void MIDIWorkspacePanel::Draw(Control::AppState& state, Control::SessionController& session, ImVec2 workPos,
                                ImVec2 workSize, float topSectionHeight, ImGuiWindowFlags windowFlags) {
    EnsureInitialized(state);

    audioEngine_.Update(state.backend.get(), session_.GetProject(), ImGui::GetIO().DeltaTime);
    HandleKeyboardShortcuts(state);

    const float leftWidth = workSize.x * 0.47F;
    ImGui::SetNextWindowPos(workPos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(leftWidth, topSectionHeight), ImGuiCond_Always);
    if (ImGui::Begin("65C02 MIDI Studio — Tracks & Instruments", nullptr, windowFlags | ImGuiWindowFlags_NoMove)) {
        DrawTopRowModeAndFileBar(state);
        ImGui::Separator();
        DrawSecondRowTransportAndPipelineBar(state, session);
        ImGui::Separator();

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float trackListW = avail.x * 0.44F;
        const float inspectorW = avail.x - trackListW - ImGui::GetStyle().ItemSpacing.x;
        DrawTrackListPanel(state, trackListW, avail.y);
        ImGui::SameLine();
        DrawTrackInspectorPanel(state, inspectorW, avail.y);
    }
    ImGui::End();

    const float bottomY = workPos.y + topSectionHeight;
    const float bottomH = workSize.y - topSectionHeight;
    ImGui::SetNextWindowPos(ImVec2(workPos.x, bottomY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(workSize.x, bottomH), ImGuiCond_Always);
    if (ImGui::Begin("Piano Roll & Velocity Editor", nullptr, windowFlags | ImGuiWindowFlags_NoMove)) {
        DrawPianoRollToolbar(state);
        ImGui::Separator();
        DrawInteractivePianoRollAndVelocity(state);
    }
    ImGui::End();
}

}  // namespace GUI
