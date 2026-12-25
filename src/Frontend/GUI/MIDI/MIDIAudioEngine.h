#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include "Frontend/GUI/MIDI/MIDIFile.h"
#include "Frontend/GUI/MIDI/MIDISequencerTransport.h"
#include "Frontend/GUI/MIDI/SIDLiveSynthesizer.h"

namespace Backend {
class IEmulatorBackend;
}

namespace GUI::MIDI {

class MIDIAudioEngine {
   public:
    MIDIAudioEngine() = default;

    void Update(Backend::IEmulatorBackend* backend, const MIDIProject& project, float deltaSeconds);

    void TriggerAuditionNote(Backend::IEmulatorBackend* backend, int channel, int program, int note, int velocity,
                             std::uint8_t customWaveOverride = 0,
                             MIDITrackRole role = MIDITrackRole::Melody);
    void ReleaseAuditionNote(Backend::IEmulatorBackend* backend);

    void Play(Backend::IEmulatorBackend* backend, const MIDIProject& project);
    void Pause(Backend::IEmulatorBackend* backend);
    void Stop(Backend::IEmulatorBackend* backend);
    void Reset(Backend::IEmulatorBackend* backend);
    void Reset();
    void AllNotesOff(Hardware::SID& sid);

    [[nodiscard]] bool IsPlaying() const { return transport_.IsPlaying(); }
    [[nodiscard]] bool IsActive() const { return transport_.IsPlaying() || auditionActive_ || synth_.AnyVoiceActive(); }

    [[nodiscard]] double GetPlayheadBeats() const { return transport_.GetPlayheadBeats(); }
    void SetPlayheadBeats(double beats);

    [[nodiscard]] bool IsLoopEnabled() const { return transport_.IsLoopEnabled(); }
    void SetLoopEnabled(bool loop) { transport_.SetLoopEnabled(loop); }

    [[nodiscard]] double GetLoopStartBeats() const { return transport_.GetLoopStartBeats(); }
    [[nodiscard]] double GetLoopEndBeats() const { return transport_.GetLoopEndBeats(); }
    void SetLoopRegion(double startBeats, double endBeats) { transport_.SetLoopRegion(startBeats, endBeats); }

    [[nodiscard]] bool IsNTSC() const { return synth_.IsNTSC(); }
    void SetNTSC(bool ntsc) { synth_.SetNTSC(ntsc); }
    void SetProjectRevision(std::uint64_t revision) noexcept;

    [[nodiscard]] const std::array<ActiveSIDVoice, 3>& GetVoices() const { return synth_.GetVoices(); }

    [[nodiscard]] const MIDISequencerTransport& GetTransport() const { return transport_; }
    [[nodiscard]] MIDISequencerTransport& GetTransport() { return transport_; }

    [[nodiscard]] const SIDLiveSynthesizer& GetSynthesizer() const { return synth_; }
    [[nodiscard]] SIDLiveSynthesizer& GetSynthesizer() { return synth_; }

   private:
    MIDISequencerTransport transport_;
    SIDLiveSynthesizer synth_;

    double effectAccumulatorSec_ = 0.0;

    bool auditionActive_ = false;
    int auditionVoiceIndex_ = 0;
    int auditionNote_ = -1;
    int auditionChannel_ = 0;
    double auditionElapsedSec_ = 0.0;
    bool auditionReleased_ = false;

    Backend::IEmulatorBackend* lastSidBackend_ = nullptr;
    bool lastSidReady_ = false;
    bool lastSidNtsc_ = true;

    const MIDIProject* lastChannelProject_ = nullptr;
    std::size_t lastChannelTrackCount_ = 0;
    std::uint32_t lastChannelNextNoteId_ = 0;
    std::uint64_t projectRevision_ = 0;
    std::uint64_t lastChannelRevision_ = std::numeric_limits<std::uint64_t>::max();
    int cachedMainChannel_ = -1;
    int cachedBassChannel_ = -1;

    void EnsureSIDReady(Backend::IEmulatorBackend* backend);
};

}  // namespace GUI::MIDI
