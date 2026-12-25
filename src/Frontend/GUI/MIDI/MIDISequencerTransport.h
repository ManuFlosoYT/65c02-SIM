#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include "Frontend/GUI/MIDI/MIDIFile.h"
#include "Frontend/GUI/MIDI/SIDLiveSynthesizer.h"
#include "Hardware/Audio/SID.h"

namespace GUI::MIDI {

class MIDISequencerTransport {
   public:
    MIDISequencerTransport() = default;

    void Play(const MIDIProject& project);
    void Pause();
    void Stop();
    void Reset();

    [[nodiscard]] bool IsPlaying() const { return playing_; }

    [[nodiscard]] double GetPlayheadBeats() const { return playheadBeats_; }
    void SetPlayheadBeats(double beats, SIDLiveSynthesizer& synth);

    [[nodiscard]] double GetPlayheadSeconds() const { return playheadSeconds_; }
    void SetPlayheadSeconds(double seconds) { playheadSeconds_ = seconds; }

    [[nodiscard]] bool IsLoopEnabled() const { return loopEnabled_; }
    void SetLoopEnabled(bool loop) { loopEnabled_ = loop; }

    [[nodiscard]] double GetLoopStartBeats() const { return loopStartBeats_; }
    [[nodiscard]] double GetLoopEndBeats() const { return loopEndBeats_; }
    void SetLoopRegion(double startBeats, double endBeats);

    void ClearSequenceNotes() { activeNotes_.clear(); }
    void SetProjectRevision(std::uint64_t revision) noexcept;
    void InvalidateEventIndex() noexcept { indexBuilt_ = false; }

    void StepSequencerSlice(Hardware::SID& sid, const MIDIProject& project, double sliceStartSec,
                            double sliceEndSec, SIDLiveSynthesizer& synth, int mainChannel, int bassChannel);

    void AdvanceStep(Hardware::SID& sid, const MIDIProject& project, double stepSec,
                     SIDLiveSynthesizer& synth, int mainChannel, int bassChannel);

   private:
    struct NoteEvent {
        double startBeat = 0.0;
        double startSec = 0.0;
        double endSec = 0.0;
        std::size_t trackIdx = 0;
        std::uint32_t noteId = 0;
        int channel = 0;
        int program = 0;
        int pitch = 60;
        int velocity = 100;
        int priority = 0;
        std::uint32_t features = 0;
        MIDITrackRole role = MIDITrackRole::Harmony;
        std::uint8_t customWaveOverride = 0;
    };

    struct ActiveNote {
        std::uint32_t noteId = 0;
        std::size_t trackIdx = 0;
        double endSec = 0.0;
    };

    void EnsureEventIndex(const MIDIProject& project, Hardware::SIDModel model,
                          int mainChannel, int bassChannel, double sliceStartSec);
    void SeekToSeconds(double sliceStartSec);

    bool playing_ = false;
    double playheadBeats_ = 0.0;
    double playheadSeconds_ = 0.0;

    bool loopEnabled_ = true;
    double loopStartBeats_ = 0.0;
    double loopEndBeats_ = 16.0;

    std::vector<NoteEvent> events_;
    std::size_t nextEventIdx_ = 0;
    double lastSliceEndSec_ = 0.0;
    bool seekPending_ = true;
    bool indexBuilt_ = false;
    std::uint64_t projectRevision_ = 0;
    std::uint64_t indexedRevision_ = 0;
    const MIDIProject* lastProjectPtr_ = nullptr;
    std::size_t lastTrackCount_ = 0;
    std::size_t lastTotalNotes_ = 0;
    double lastBpm_ = 0.0;
    std::uint32_t lastNextNoteId_ = 0;
    int lastMainChannel_ = -1;
    int lastBassChannel_ = -1;
    Hardware::SIDModel lastModel_ = Hardware::SIDModel::MOS8580;

    std::vector<ActiveNote> activeNotes_;
    std::vector<std::size_t> pendingEventIndices_;
};

}  // namespace GUI::MIDI
