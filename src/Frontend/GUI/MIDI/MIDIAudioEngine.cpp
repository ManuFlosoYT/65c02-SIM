#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/MIDI/MIDIVoiceAllocator.h"

namespace GUI::MIDI {

void MIDIAudioEngine::SetProjectRevision(std::uint64_t revision) noexcept {
    projectRevision_ = revision;
    transport_.SetProjectRevision(revision);
}

void MIDIAudioEngine::EnsureSIDReady(Backend::IEmulatorBackend* backend) {
    if (backend == nullptr) {
        return;
    }
    backend->Pause();
    backend->WaitUntilSafeToMutate();
    Hardware::SID& sid = backend->GetSID();
    if (!sid.IsSoundEnabled()) {
        sid.EnableSound(true);
    }
    sid.SetEmulationPaused(false);
    constexpr double CLOCK_NTSC_HZ = 1000000.0;
    constexpr double CLOCK_PAL_HZ = 985248.0;
    const double sidClock = synth_.IsNTSC() ? CLOCK_NTSC_HZ : CLOCK_PAL_HZ;
    sid.SetCpuClockRate(sidClock);
    if (synth_.GetRegCache(0x18) == -1) {
        synth_.WriteReg(sid, 0x18, 0x0F, true);
    }
    lastSidBackend_ = backend;
    lastSidNtsc_ = synth_.IsNTSC();
    lastSidReady_ = true;
}

void MIDIAudioEngine::TriggerAuditionNote(Backend::IEmulatorBackend* backend, int channel, int program, int note,
                                          int velocity, std::uint8_t customWaveOverride, MIDITrackRole role) {
    if (backend == nullptr) {
        return;
    }
    backend->Pause();
    synth_.ResetRegCache();
    EnsureSIDReady(backend);
    Hardware::SID& sid = backend->GetSID();

    const SIDPatchParams params =
        MIDISoundBank::GetInstrumentParams(program, channel, note, velocity, sid.GetModel(), customWaveOverride);

    int voiceIdx = 0;
    if (auditionActive_ && auditionVoiceIndex_ >= 0 && auditionVoiceIndex_ < 3) {
        voiceIdx = auditionVoiceIndex_;
    } else if (synth_.AnyVoiceActive()) {
        voiceIdx = synth_.AllocateVoice(note, channel, transport_.GetPlayheadSeconds(), params.features, role, channel, -1);
        if (voiceIdx < 0) {
            voiceIdx = 0;
        }
    }

    synth_.TriggerVoiceNoteOn(sid, voiceIdx, channel, program, note, velocity, transport_.GetPlayheadSeconds(), role,
                              channel, -1, customWaveOverride);

    auditionActive_ = true;
    auditionVoiceIndex_ = voiceIdx;
    auditionNote_ = note;
    auditionChannel_ = channel;
    auditionElapsedSec_ = 0.0;
    auditionReleased_ = false;

    sid.Clock(256U);
}

void MIDIAudioEngine::ReleaseAuditionNote(Backend::IEmulatorBackend* backend) {
    if (!auditionActive_) {
        return;
    }
    auditionReleased_ = true;
    if (auditionElapsedSec_ >= 0.12 && backend != nullptr) {
        Hardware::SID& sid = backend->GetSID();
        synth_.TriggerVoiceNoteOff(sid, auditionVoiceIndex_);
        auditionActive_ = false;
        auditionReleased_ = false;
    }
}

void MIDIAudioEngine::Play(Backend::IEmulatorBackend* backend, const MIDIProject& project) {
    if (backend == nullptr) {
        return;
    }
    backend->Pause();
    synth_.ResetRegCache();
    EnsureSIDReady(backend);
    transport_.Play(project);
}

void MIDIAudioEngine::Pause(Backend::IEmulatorBackend* backend) {
    transport_.Pause();
    lastSidReady_ = false;
    if (backend == nullptr) {
        return;
    }
    Hardware::SID& sid = backend->GetSID();
    AllNotesOff(sid);
    sid.SetEmulationPaused(backend->IsPaused());
    sid.SetCpuClockRate(static_cast<double>(backend->GetTargetIPS()));
}

void MIDIAudioEngine::Stop(Backend::IEmulatorBackend* backend) {
    transport_.Stop();
    auditionActive_ = false;
    auditionReleased_ = false;
    lastSidReady_ = false;
    synth_.ResetRegCache();
    if (backend == nullptr) {
        return;
    }
    Hardware::SID& sid = backend->GetSID();
    AllNotesOff(sid);
    sid.SetEmulationPaused(backend->IsPaused());
    sid.SetCpuClockRate(static_cast<double>(backend->GetTargetIPS()));
}

void MIDIAudioEngine::Reset(Backend::IEmulatorBackend* backend) {
    synth_.ResetRegCache();
    lastSidReady_ = false;
    lastSidBackend_ = nullptr;
    Stop(backend);
}

void MIDIAudioEngine::Reset() {
    synth_.Reset();
    transport_.Reset();
    lastSidReady_ = false;
    lastSidBackend_ = nullptr;
    lastChannelRevision_ = std::numeric_limits<std::uint64_t>::max();
    lastChannelProject_ = nullptr;
}

void MIDIAudioEngine::AllNotesOff(Hardware::SID& sid) {
    synth_.AllNotesOff(sid);
    transport_.ClearSequenceNotes();
}

void MIDIAudioEngine::SetPlayheadBeats(double beats) {
    transport_.SetPlayheadBeats(beats, synth_);
}

void MIDIAudioEngine::Update(Backend::IEmulatorBackend* backend, const MIDIProject& project, float deltaSeconds) {
    if (!IsActive() || backend == nullptr) {
        return;
    }

    if (!lastSidReady_ || lastSidBackend_ != backend || lastSidNtsc_ != synth_.IsNTSC() ||
        synth_.GetRegCache(0x18) == -1) {
        EnsureSIDReady(backend);
    }
    Hardware::SID& sid = backend->GetSID();

    const double clampedDelta = static_cast<double>(std::clamp(deltaSeconds, 0.001F, 0.050F));
    constexpr double SLICE_SEC = 0.001;
    const std::uint32_t cyclesPerMs = synth_.IsNTSC() ? 1000U : 985U;

    if (lastChannelRevision_ != projectRevision_ ||
        lastChannelProject_ != &project ||
        lastChannelTrackCount_ != project.tracks.size() ||
        lastChannelNextNoteId_ != project.nextNoteId) {
        MIDIVoiceAllocator::DetectProjectChannels(project, cachedMainChannel_, cachedBassChannel_);
        lastChannelRevision_ = projectRevision_;
        lastChannelProject_ = &project;
        lastChannelTrackCount_ = project.tracks.size();
        lastChannelNextNoteId_ = project.nextNoteId;
    }
    const int mainChannel = cachedMainChannel_;
    const int bassChannel = cachedBassChannel_;

    double remainingSec = clampedDelta;
    while (remainingSec >= (SLICE_SEC * 0.5)) {
        const double stepSec = std::min(remainingSec, SLICE_SEC);
        remainingSec -= stepSec;

        if (transport_.IsPlaying()) {
            transport_.AdvanceStep(sid, project, stepSec, synth_, mainChannel, bassChannel);
        }

        if (auditionActive_) {
            auditionElapsedSec_ += stepSec;
            const bool isDrum = (auditionChannel_ == 9);
            if ((isDrum && auditionElapsedSec_ >= 0.15) || (auditionReleased_ && auditionElapsedSec_ >= 0.12)) {
                synth_.TriggerVoiceNoteOff(sid, auditionVoiceIndex_);
                auditionActive_ = false;
                auditionReleased_ = false;
            }
        }

        effectAccumulatorSec_ += stepSec;
        while (effectAccumulatorSec_ >= 0.010) {
            effectAccumulatorSec_ -= 0.010;
            synth_.StepModulationEffects(sid, 0.010, mainChannel);
        }

        sid.Clock(cyclesPerMs);
    }
}

}  // namespace GUI::MIDI
