#include "Frontend/GUI/MIDI/PianoRollController.h"
#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDIVoiceAllocator.h"
#include "Backend/IEmulatorBackend.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>

namespace GUI::MIDI {

namespace {

bool PointInRect(const ImVec2& p, const ImVec2& rMin, const ImVec2& rMax) noexcept {
    return p.x >= rMin.x && p.x <= rMax.x && p.y >= rMin.y && p.y <= rMax.y;
}

Hardware::SIDModel ResolveChipModel(const Backend::IEmulatorBackend* backend) {
    return backend != nullptr ? backend->GetSID().GetModel() : Hardware::SIDModel::MOS8580;
}

} // namespace

PianoRollLayout PianoRollLayout::Compute(ImVec2 origin, ImVec2 available, float rowHeight) noexcept {
    PianoRollLayout layout;
    layout.canvasOrigin = origin;
    layout.avail = available;
    layout.gridWidth = std::max(50.0F, available.x - PIANO_ROLL_KEYBOARD_WIDTH);
    layout.gridHeight = std::max(50.0F, available.y - PIANO_ROLL_RULER_HEIGHT - PIANO_ROLL_VELOCITY_HEIGHT);
    layout.maxScrollY = std::max(0.0F, (static_cast<float>(PIANO_ROLL_NUM_PITCHES) * rowHeight) - layout.gridHeight);

    layout.rulerMin = ImVec2(origin.x + PIANO_ROLL_KEYBOARD_WIDTH, origin.y);
    layout.rulerMax = ImVec2(origin.x + available.x, origin.y + PIANO_ROLL_RULER_HEIGHT);
    layout.keysMin = ImVec2(origin.x, origin.y + PIANO_ROLL_RULER_HEIGHT);
    layout.keysMax = ImVec2(origin.x + PIANO_ROLL_KEYBOARD_WIDTH, origin.y + PIANO_ROLL_RULER_HEIGHT + layout.gridHeight);
    layout.gridMin = ImVec2(origin.x + PIANO_ROLL_KEYBOARD_WIDTH, origin.y + PIANO_ROLL_RULER_HEIGHT);
    layout.gridMax = ImVec2(origin.x + available.x, origin.y + PIANO_ROLL_RULER_HEIGHT + layout.gridHeight);
    layout.velLabelMin = ImVec2(origin.x, layout.gridMax.y);
    layout.velLabelMax = ImVec2(origin.x + PIANO_ROLL_KEYBOARD_WIDTH, origin.y + available.y);
    layout.velMin = ImVec2(origin.x + PIANO_ROLL_KEYBOARD_WIDTH, layout.gridMax.y);
    layout.velMax = ImVec2(origin.x + available.x, origin.y + available.y);
    return layout;
}

void PianoRollController::EnsureInitialScroll(const MIDITrack& activeTrack, float gridHeight) {
    if (initialScrollSet_) {
        return;
    }
    const int centerPitch = (activeTrack.channel == 9) ? 42 : 64;
    const int rowFromTop = PIANO_ROLL_MAX_PITCH - centerPitch;
    scrollY_ = std::max(0.0F, (static_cast<float>(rowFromTop) * rowHeight_) - (gridHeight * 0.45F));
    initialScrollSet_ = true;
}

void PianoRollController::ClampScroll(float maxScrollY) {
    scrollY_ = std::clamp(scrollY_, 0.0F, maxScrollY);
    scrollX_ = std::max(0.0F, scrollX_);
}

void PianoRollController::ZoomHorizontal(float delta) noexcept {
    pixelsPerBeat_ = std::clamp(pixelsPerBeat_ + delta, 30.0F, 240.0F);
}

void PianoRollController::ZoomVertical(float delta) noexcept {
    rowHeight_ = std::clamp(rowHeight_ + delta, 12.0F, 28.0F);
}

double PianoRollController::ScreenXToBeat(float x, const PianoRollLayout& layout) const {
    return std::max(0.0, static_cast<double>((x - layout.gridMin.x + scrollX_) / pixelsPerBeat_));
}

float PianoRollController::BeatToScreenX(double beat, const PianoRollLayout& layout) const {
    return layout.gridMin.x + static_cast<float>(beat * static_cast<double>(pixelsPerBeat_)) - scrollX_;
}

int PianoRollController::ScreenYToPitch(float y, const PianoRollLayout& layout) const {
    const int rowFromTop = static_cast<int>(std::floor((y - layout.gridMin.y + scrollY_) / rowHeight_));
    return std::clamp(PIANO_ROLL_MAX_PITCH - rowFromTop, PIANO_ROLL_MIN_PITCH, PIANO_ROLL_MAX_PITCH);
}

float PianoRollController::PitchToScreenY(int pitch, const PianoRollLayout& layout) const {
    const int rowFromTop = PIANO_ROLL_MAX_PITCH - pitch;
    return layout.gridMin.y + (static_cast<float>(rowFromTop) * rowHeight_) - scrollY_;
}

double PianoRollController::SnapBeatValue(double beat, double snapBeats) {
    if (snapBeats <= 0.0) {
        return std::max(0.0, beat);
    }
    return std::max(0.0, std::round(beat / snapBeats) * snapBeats);
}

double PianoRollController::FloorSnapBeatValue(double beat, double snapBeats) {
    if (snapBeats <= 0.0) {
        return std::max(0.0, beat);
    }
    return std::max(0.0, std::floor(beat / snapBeats) * snapBeats);
}

std::string PianoRollController::PitchToNoteName(int pitch) {
    static constexpr std::array<const char*, 12> NOTE_NAMES = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    const int clamped = std::clamp(pitch, 0, 127);
    const int octave = (clamped / 12) - 1;
    const auto noteIdx = static_cast<std::size_t>(clamped % 12);
    return std::format("{}{}", NOTE_NAMES.at(noteIdx), octave);
}

bool PianoRollController::IsBlackKey(int pitch) noexcept {
    const int semitone = pitch % 12;
    return semitone == 1 || semitone == 3 || semitone == 6 || semitone == 8 || semitone == 10;
}

std::size_t PianoRollController::FindHitNoteIndex(const MIDITrack& track, const PianoRollLayout& layout, float mouseX,
                                                  int clickPitch, bool& outRightEdge) const {
    outRightEdge = false;
    for (std::size_t idx = 0; idx < track.notes.size(); ++idx) {
        const auto& note = track.notes.at(idx);
        if (note.pitch != clickPitch) {
            continue;
        }
        const float nx0 = BeatToScreenX(note.startBeat, layout);
        const float nx1 = BeatToScreenX(note.startBeat + note.durationBeats, layout);
        if (mouseX >= nx0 && mouseX <= nx1) {
            outRightEdge = (nx1 - mouseX) <= 7.0F;
            return idx;
        }
    }
    return track.notes.size();
}

void PianoRollController::HandleWheelAndPan(const PianoRollLayout& layout, bool canvasHovered, const ImGuiIO& io) {
    if (!canvasHovered) {
        return;
    }
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        scrollX_ = std::max(0.0F, scrollX_ - io.MouseDelta.x);
        scrollY_ = std::clamp(scrollY_ - io.MouseDelta.y, 0.0F, layout.maxScrollY);
    }
    if (std::abs(io.MouseWheel) > 0.0F) {
        if (io.KeyCtrl) {
            ZoomHorizontal(io.MouseWheel * 12.0F);
        } else if (io.KeyShift) {
            scrollX_ = std::max(0.0F, scrollX_ - (io.MouseWheel * 48.0F));
        } else {
            scrollY_ = std::clamp(scrollY_ - (io.MouseWheel * 32.0F), 0.0F, layout.maxScrollY);
        }
    }
}

void PianoRollController::BeginLeftMouseAction(const PianoRollLayout& layout, MIDIProjectSession& session,
                                                 MIDIAudioEngine& audioEngine, Backend::IEmulatorBackend* backend,
                                                 MIDITrack& activeTrack, MIDITrackRole activeRole, const ImGuiIO& io,
                                                 const ImVec2& mousePos) {
    if (PointInRect(mousePos, layout.rulerMin, layout.rulerMax)) {
        dragMode_ = DragMode::ScrubTimeline;
        audioEngine.SetPlayheadBeats(SnapBeatValue(ScreenXToBeat(mousePos.x, layout), snapBeats_));
        return;
    }
    if (PointInRect(mousePos, layout.keysMin, layout.keysMax)) {
        dragMode_ = DragMode::PianoKeyAudition;
        const int pitch = ScreenYToPitch(mousePos.y, layout);
        lastAuditionedPitch_ = pitch;
        audioEngine.TriggerAuditionNote(backend, activeTrack.channel, activeTrack.program, pitch, 108,
                                        activeTrack.customWaveOverride, activeRole);
        return;
    }
    if (PointInRect(mousePos, layout.velMin, layout.velMax)) {
        dragMode_ = DragMode::VelocityEdit;
        session.PushUndoState();
        return;
    }
    if (!PointInRect(mousePos, layout.gridMin, layout.gridMax)) {
        return;
    }

    const double clickBeat = ScreenXToBeat(mousePos.x, layout);
    const int clickPitch = ScreenYToPitch(mousePos.y, layout);
    bool hitRightEdge = false;
    const std::size_t hitIdx = FindHitNoteIndex(activeTrack, layout, mousePos.x, clickPitch, hitRightEdge);

    if (hitIdx < activeTrack.notes.size()) {
        auto& hitNote = activeTrack.notes.at(hitIdx);
        session.PushUndoState();
        if (!io.KeyShift) {
            for (auto& n : activeTrack.notes) {
                n.selected = false;
            }
        }
        hitNote.selected = true;
        activeNoteId_ = hitNote.id;
        dragStartBeat_ = clickBeat;
        noteOrigStartBeat_ = hitNote.startBeat;
        lastAuditionedPitch_ = hitNote.pitch;

        if (hitRightEdge) {
            dragMode_ = DragMode::ResizeNote;
        } else {
            dragMode_ = DragMode::MoveNote;
            audioEngine.TriggerAuditionNote(backend, activeTrack.channel, activeTrack.program, hitNote.pitch,
                                            hitNote.velocity, activeTrack.customWaveOverride, activeRole);
        }
        return;
    }

    if (io.KeyShift) {
        dragMode_ = DragMode::BoxSelect;
        boxSelectStart_ = mousePos;
        boxSelectEnd_ = mousePos;
        return;
    }

    session.PushUndoState();
    for (auto& n : activeTrack.notes) {
        n.selected = false;
    }
    auto& project = session.GetProject();
    MIDINote newNote;
    newNote.id = project.nextNoteId++;
    newNote.pitch = clickPitch;
    newNote.velocity = 100;
    newNote.startBeat = FloorSnapBeatValue(clickBeat, snapBeats_);
    newNote.durationBeats = std::max(0.125, defaultNoteDurationBeats_);
    newNote.selected = true;

    activeNoteId_ = newNote.id;
    noteOrigStartBeat_ = newNote.startBeat;
    lastAuditionedPitch_ = newNote.pitch;
    activeTrack.notes.push_back(newNote);

    session.RecomputeAllocation(ResolveChipModel(backend));
    audioEngine.TriggerAuditionNote(backend, activeTrack.channel, activeTrack.program, clickPitch, 100,
                                    activeTrack.customWaveOverride, activeRole);
    dragMode_ = DragMode::CreateNote;
    session.SetStatusLog(std::format("Placed note {} ({}) at beat {:.2f}", PitchToNoteName(clickPitch),
                                     clickPitch, newNote.startBeat));
}

void PianoRollController::UpdateActiveDrag(const PianoRollLayout& layout, MIDIAudioEngine& audioEngine,
                                           Backend::IEmulatorBackend* backend, MIDITrack& activeTrack,
                                           MIDITrackRole activeRole, const ImVec2& mousePos) {
    if (dragMode_ == DragMode::ScrubTimeline) {
        audioEngine.SetPlayheadBeats(SnapBeatValue(ScreenXToBeat(mousePos.x, layout), snapBeats_));
    } else if (dragMode_ == DragMode::PianoKeyAudition) {
        const int pitch = ScreenYToPitch(mousePos.y, layout);
        if (pitch != lastAuditionedPitch_) {
            lastAuditionedPitch_ = pitch;
            audioEngine.TriggerAuditionNote(backend, activeTrack.channel, activeTrack.program, pitch, 108,
                                            activeTrack.customWaveOverride, activeRole);
        }
    } else if (dragMode_ == DragMode::CreateNote || dragMode_ == DragMode::ResizeNote) {
        for (auto& note : activeTrack.notes) {
            if (note.id == activeNoteId_) {
                const double endBeat = SnapBeatValue(ScreenXToBeat(mousePos.x, layout), snapBeats_);
                const double minStep = (snapBeats_ > 0.0) ? snapBeats_ : 0.125;
                note.durationBeats = std::max(minStep, endBeat - note.startBeat);
                defaultNoteDurationBeats_ = note.durationBeats;
                break;
            }
        }
    } else if (dragMode_ == DragMode::MoveNote) {
        const double curBeat = ScreenXToBeat(mousePos.x, layout);
        const int curPitch = ScreenYToPitch(mousePos.y, layout);
        for (auto& note : activeTrack.notes) {
            if (note.id == activeNoteId_) {
                const double deltaBeats = curBeat - dragStartBeat_;
                note.startBeat = SnapBeatValue(noteOrigStartBeat_ + deltaBeats, snapBeats_);
                note.pitch = curPitch;
                if (curPitch != lastAuditionedPitch_) {
                    lastAuditionedPitch_ = curPitch;
                    audioEngine.TriggerAuditionNote(backend, activeTrack.channel, activeTrack.program, curPitch,
                                                    note.velocity, activeTrack.customWaveOverride, activeRole);
                }
                break;
            }
        }
    } else if (dragMode_ == DragMode::BoxSelect) {
        boxSelectEnd_ = mousePos;
        const float bx0 = std::min(boxSelectStart_.x, boxSelectEnd_.x);
        const float bx1 = std::max(boxSelectStart_.x, boxSelectEnd_.x);
        const float by0 = std::min(boxSelectStart_.y, boxSelectEnd_.y);
        const float by1 = std::max(boxSelectStart_.y, boxSelectEnd_.y);
        for (auto& note : activeTrack.notes) {
            const float nx0 = BeatToScreenX(note.startBeat, layout);
            const float nx1 = BeatToScreenX(note.startBeat + note.durationBeats, layout);
            const float ny0 = PitchToScreenY(note.pitch, layout);
            const float ny1 = ny0 + rowHeight_;
            note.selected = (nx1 >= bx0 && nx0 <= bx1 && ny1 >= by0 && ny0 <= by1);
        }
    } else if (dragMode_ == DragMode::VelocityEdit) {
        const float normY = std::clamp((layout.velMax.y - mousePos.y) / (layout.velMax.y - layout.velMin.y - 6.0F), 0.0F, 1.0F);
        const int newVel = std::clamp(static_cast<int>(std::round(normY * 127.0F)), 1, 127);
        for (auto& note : activeTrack.notes) {
            const float nx0 = BeatToScreenX(note.startBeat, layout);
            const float nx1 = std::max(nx0 + 8.0F, BeatToScreenX(note.startBeat + note.durationBeats, layout));
            if (mousePos.x >= nx0 - 4.0F && mousePos.x <= nx1 + 4.0F) {
                note.velocity = newVel;
                const int sustainNib = std::clamp(4 + ((newVel * 11) / 127), 4, 15);
                const int cutoffHz = 280 + ((newVel * 3200) / 127);
                ImGui::BeginTooltip();
                const std::string tip =
                    std::format("Velocity: {} | SID Sustain: 0x{:X} | Filter Cutoff: ~{} Hz", newVel, sustainNib,
                                cutoffHz);
                ImGui::TextUnformatted(tip.c_str());
                ImGui::EndTooltip();
            }
        }
    }
}

void PianoRollController::FinishDrag(MIDIProjectSession& session, MIDIAudioEngine& audioEngine,
                                     Backend::IEmulatorBackend* backend) {
    if (dragMode_ == DragMode::CreateNote || dragMode_ == DragMode::MoveNote ||
        dragMode_ == DragMode::PianoKeyAudition) {
        audioEngine.ReleaseAuditionNote(backend);
    }
    if (dragMode_ == DragMode::CreateNote || dragMode_ == DragMode::MoveNote ||
        dragMode_ == DragMode::ResizeNote) {
        session.RecomputeAllocation(ResolveChipModel(backend));
    }
    dragMode_ = DragMode::None;
    lastAuditionedPitch_ = -1;
}

void PianoRollController::HandleInteraction(const PianoRollLayout& layout, MIDIProjectSession& session,
                                            MIDIAudioEngine& audioEngine, Backend::IEmulatorBackend* backend,
                                            bool canvasHovered) {
    auto& project = session.GetProject();
    if (project.tracks.empty()) {
        return;
    }
    const std::size_t trackIdx =
        session.GetSelectedTrackIndex() < project.tracks.size() ? session.GetSelectedTrackIndex() : 0U;
    auto& activeTrack = project.tracks.at(trackIdx);

    int mainCh = -1;
    int bassCh = -1;
    MIDIVoiceAllocator::DetectProjectChannels(project, mainCh, bassCh);
    const MIDITrackRole activeRole = MIDIVoiceAllocator::ResolveTrackRole(
        activeTrack.isMainTrack ? MIDITrackRole::Melody : activeTrack.role, activeTrack.channel, mainCh, bassCh);

    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mousePos = io.MousePos;

    if (canvasHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        BeginLeftMouseAction(layout, session, audioEngine, backend, activeTrack, activeRole, io, mousePos);
    }

    if (canvasHovered && PointInRect(mousePos, layout.gridMin, layout.gridMax) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        const int clickPitch = ScreenYToPitch(mousePos.y, layout);
        bool unusedRightEdge = false;
        const std::size_t hitIdx = FindHitNoteIndex(activeTrack, layout, mousePos.x, clickPitch, unusedRightEdge);
        if (hitIdx < activeTrack.notes.size()) {
            session.PushUndoState();
            activeTrack.notes.erase(activeTrack.notes.begin() + static_cast<std::ptrdiff_t>(hitIdx));
            session.RecomputeAllocation(ResolveChipModel(backend));
            session.SetStatusLog("Deleted note.");
        }
    }

    if (dragMode_ != DragMode::None && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        UpdateActiveDrag(layout, audioEngine, backend, activeTrack, activeRole, mousePos);
    }

    if (dragMode_ != DragMode::None && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        FinishDrag(session, audioEngine, backend);
    }
}

} // namespace GUI::MIDI
