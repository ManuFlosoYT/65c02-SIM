#include "Frontend/GUI/MIDI/MIDISequencerTransport.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include "Frontend/GUI/MIDI/MIDIVoiceAllocator.h"

namespace GUI::MIDI {

void MIDISequencerTransport::SetProjectRevision(std::uint64_t revision) noexcept {
    if (projectRevision_ != revision) {
        projectRevision_ = revision;
        indexBuilt_ = false;
    }
}

void MIDISequencerTransport::SeekToSeconds(double sliceStartSec) {
    const double target = sliceStartSec - 1e-6;
    const auto it = std::lower_bound(
        events_.begin(), events_.end(), target,
        [](const NoteEvent& ev, double val) { return ev.startSec < val; });
    nextEventIdx_ = static_cast<std::size_t>(it - events_.begin());
    lastSliceEndSec_ = sliceStartSec;
    seekPending_ = false;
}

void MIDISequencerTransport::EnsureEventIndex(const MIDIProject& project, Hardware::SIDModel model,
                                              int mainChannel, int bassChannel, double sliceStartSec) {
    std::size_t totalNotes = 0;
    for (const auto& track : project.tracks) {
        totalNotes += track.notes.size();
    }

    const bool unchanged = indexBuilt_ &&
                           indexedRevision_ == projectRevision_ &&
                           lastProjectPtr_ == &project &&
                           lastTrackCount_ == project.tracks.size() &&
                           lastTotalNotes_ == totalNotes &&
                           lastBpm_ == project.bpm &&
                           lastNextNoteId_ == project.nextNoteId &&
                           lastMainChannel_ == mainChannel &&
                           lastBassChannel_ == bassChannel &&
                           lastModel_ == model;
    if (unchanged) {
        return;
    }

    events_.clear();
    events_.reserve(totalNotes);

    for (std::size_t trackIdx = 0; trackIdx < project.tracks.size(); ++trackIdx) {
        const auto& track = project.tracks.at(trackIdx);
        const bool isPercussion = (track.channel == 9 || track.role == MIDITrackRole::Percussion);
        const MIDITrackRole effectiveRole =
            MIDIVoiceAllocator::ResolveTrackRole(track.role, track.channel, mainChannel, bassChannel);

        for (const auto& note : track.notes) {
            const double noteStartSec = project.BeatsToSeconds(note.startBeat);
            double noteEndSec = project.BeatsToSeconds(note.startBeat + note.durationBeats);
            const SIDPatchParams params = MIDISoundBank::GetInstrumentParams(
                track.program, track.channel, note.pitch, note.velocity, model, track.customWaveOverride);
            if (isPercussion) {
                const double drumMaxEndSec = noteStartSec + static_cast<double>(params.maxDrumLengthSec);
                noteEndSec = std::min(noteEndSec, drumMaxEndSec);
            }
            events_.push_back(NoteEvent{
                .startBeat = note.startBeat,
                .startSec = noteStartSec,
                .endSec = noteEndSec,
                .trackIdx = trackIdx,
                .noteId = note.id,
                .channel = track.channel,
                .program = track.program,
                .pitch = note.pitch,
                .velocity = note.velocity,
                .priority = MIDIVoiceAllocator::ComputeNotePriority(note.pitch, effectiveRole, false, track.channel),
                .features = params.features,
                .role = effectiveRole,
                .customWaveOverride = track.customWaveOverride,
            });
        }
    }

    std::sort(events_.begin(), events_.end(), [](const NoteEvent& a, const NoteEvent& b) {
        if (a.startBeat != b.startBeat) {
            return a.startBeat < b.startBeat;
        }
        return a.noteId < b.noteId;
    });

    indexedRevision_ = projectRevision_;
    lastProjectPtr_ = &project;
    lastTrackCount_ = project.tracks.size();
    lastTotalNotes_ = totalNotes;
    lastBpm_ = project.bpm;
    lastNextNoteId_ = project.nextNoteId;
    lastMainChannel_ = mainChannel;
    lastBassChannel_ = bassChannel;
    lastModel_ = model;
    indexBuilt_ = true;

    std::erase_if(activeNotes_, [&project](const ActiveNote& n) {
        return n.trackIdx >= project.tracks.size();
    });
    SeekToSeconds(sliceStartSec);
}

void MIDISequencerTransport::Play(const MIDIProject& project) {
    playheadSeconds_ = project.BeatsToSeconds(playheadBeats_);
    seekPending_ = true;
    playing_ = true;
}

void MIDISequencerTransport::Pause() {
    playing_ = false;
}

void MIDISequencerTransport::Stop() {
    playing_ = false;
    playheadBeats_ = loopEnabled_ ? loopStartBeats_ : 0.0;
    playheadSeconds_ = 0.0;
    activeNotes_.clear();
    nextEventIdx_ = 0;
    lastSliceEndSec_ = 0.0;
    seekPending_ = true;
}

void MIDISequencerTransport::Reset() {
    playing_ = false;
    playheadBeats_ = 0.0;
    playheadSeconds_ = 0.0;
    activeNotes_.clear();
    nextEventIdx_ = 0;
    lastSliceEndSec_ = 0.0;
    seekPending_ = true;
    indexBuilt_ = false;
}

void MIDISequencerTransport::SetPlayheadBeats(double beats, SIDLiveSynthesizer& synth) {
    playheadBeats_ = std::max(0.0, beats);
    activeNotes_.clear();
    seekPending_ = true;
    synth.ReleaseAllActiveVoices();
}

void MIDISequencerTransport::SetLoopRegion(double startBeats, double endBeats) {
    loopStartBeats_ = std::max(0.0, startBeats);
    loopEndBeats_ = std::max(loopStartBeats_ + 0.25, endBeats);
}

void MIDISequencerTransport::StepSequencerSlice(Hardware::SID& sid, const MIDIProject& project,
                                                double sliceStartSec, double sliceEndSec,
                                                SIDLiveSynthesizer& synth, int mainChannel, int bassChannel) {
    EnsureEventIndex(project, sid.GetModel(), mainChannel, bassChannel, sliceStartSec);

    if (seekPending_ || sliceStartSec < (lastSliceEndSec_ - 1e-6)) {
        SeekToSeconds(sliceStartSec);
    }

    bool anySolo = false;
    for (const auto& track : project.tracks) {
        if (track.solo) {
            anySolo = true;
            break;
        }
    }

    for (std::size_t idx = activeNotes_.size(); idx > 0; --idx) {
        const ActiveNote active = activeNotes_.at(idx - 1);
        const auto& track = project.tracks.at(active.trackIdx);
        const bool trackAudible = anySolo ? track.solo : !track.muted;
        if (!trackAudible || sliceEndSec >= active.endSec) {
            synth.TriggerVoiceNoteOffByNoteId(sid, active.noteId);
            activeNotes_.at(idx - 1) = activeNotes_.back();
            activeNotes_.pop_back();
        }
    }

    pendingEventIndices_.clear();
    const double upperBound = sliceEndSec - 1e-6;
    const double lowerBound = sliceStartSec - 1e-6;
    while (nextEventIdx_ < events_.size() && events_.at(nextEventIdx_).startSec < upperBound) {
        const NoteEvent& ev = events_.at(nextEventIdx_);
        if (ev.startSec >= lowerBound && sliceStartSec < ev.endSec) {
            const auto& track = project.tracks.at(ev.trackIdx);
            const bool trackAudible = anySolo ? track.solo : !track.muted;
            if (trackAudible) {
                pendingEventIndices_.push_back(nextEventIdx_);
            }
        }
        ++nextEventIdx_;
    }

    lastSliceEndSec_ = sliceEndSec;

    if (pendingEventIndices_.empty()) {
        return;
    }

    if (pendingEventIndices_.size() > 1) {
        std::sort(pendingEventIndices_.begin(), pendingEventIndices_.end(),
                  [this](std::size_t idxA, std::size_t idxB) {
                      const NoteEvent& a = events_.at(idxA);
                      const NoteEvent& b = events_.at(idxB);
                      if (std::abs(a.startSec - b.startSec) > 1e-6) {
                          return a.startSec < b.startSec;
                      }
                      return a.priority > b.priority;
                  });
    }

    for (const std::size_t evIdx : pendingEventIndices_) {
        const NoteEvent& item = events_.at(evIdx);
        const int voiceIdx = synth.AllocateVoice(item.pitch, item.channel, item.startSec, item.features, item.role,
                                                 mainChannel, bassChannel);
        if (voiceIdx >= 0) {
            synth.TriggerVoiceNoteOn(sid, voiceIdx, item.channel, item.program, item.pitch, item.velocity,
                                     item.startSec, item.role, mainChannel, bassChannel, item.customWaveOverride);
            synth.GetVoice(static_cast<std::size_t>(voiceIdx)).noteId = item.noteId;
            activeNotes_.push_back(ActiveNote{
                .noteId = item.noteId,
                .trackIdx = item.trackIdx,
                .endSec = item.endSec,
            });
        }
    }
}

void MIDISequencerTransport::AdvanceStep(Hardware::SID& sid, const MIDIProject& project, double stepSec,
                                        SIDLiveSynthesizer& synth, int mainChannel, int bassChannel) {
    if (!playing_) {
        return;
    }

    playheadSeconds_ = project.BeatsToSeconds(playheadBeats_);
    const double sliceStartSec = playheadSeconds_;
    const double sliceEndSec = sliceStartSec + stepSec;

    StepSequencerSlice(sid, project, sliceStartSec, sliceEndSec, synth, mainChannel, bassChannel);

    playheadSeconds_ = sliceEndSec;
    playheadBeats_ = project.SecondsToBeats(playheadSeconds_);

    if (loopEnabled_ && loopEndBeats_ > loopStartBeats_ && playheadBeats_ >= loopEndBeats_) {
        synth.AllNotesOff(sid);
        activeNotes_.clear();
        playheadBeats_ = loopStartBeats_;
        playheadSeconds_ = project.BeatsToSeconds(playheadBeats_);
        nextEventIdx_ = 0;
        lastSliceEndSec_ = playheadSeconds_;
        seekPending_ = true;
    } else if (!loopEnabled_) {
        const double totalBeats = std::max(project.GetTotalDurationBeats(), loopEndBeats_);
        if (playheadBeats_ >= totalBeats && !synth.AnyVoiceActive()) {
            playing_ = false;
            playheadBeats_ = 0.0;
            playheadSeconds_ = 0.0;
            activeNotes_.clear();
            nextEventIdx_ = 0;
            lastSliceEndSec_ = 0.0;
            seekPending_ = true;
        }
    }
}

}  // namespace GUI::MIDI
