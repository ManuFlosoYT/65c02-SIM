#include "Frontend/GUI/MIDI/SIDLiveSynthesizer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include "Frontend/GUI/MIDI/MIDIVoiceAllocator.h"

namespace GUI::MIDI {

namespace {

constexpr std::array<double, 16> SID_RELEASE_TIMES = {
    0.006, 0.024, 0.048, 0.072, 0.114, 0.168, 0.204, 0.240,
    0.300, 0.750, 1.500, 2.400, 3.000, 9.000, 15.000, 24.000
};

constexpr std::uint8_t REG_FREQ_LO = 0x00;
constexpr std::uint8_t REG_FREQ_HI = 0x01;
constexpr std::uint8_t REG_PW_LO = 0x02;
constexpr std::uint8_t REG_PW_HI = 0x03;
constexpr std::uint8_t REG_CTRL = 0x04;
constexpr std::uint8_t REG_AD = 0x05;
constexpr std::uint8_t REG_SR = 0x06;

constexpr std::uint8_t REG_CUTOFF_LO = 0x15;
constexpr std::uint8_t REG_CUTOFF_HI = 0x16;
constexpr std::uint8_t REG_RESON_FILT = 0x17;
constexpr std::uint8_t REG_MODE_VOL = 0x18;

constexpr std::uint8_t FILT_LP = 0x10;
constexpr std::uint8_t FILT_BP = 0x20;
constexpr std::uint8_t FILT_HP = 0x40;

constexpr std::uint8_t ENV_NONE = 0;
constexpr std::uint8_t ENV_PLUCK = 1;
constexpr std::uint8_t ENV_SWELL = 2;
constexpr std::uint8_t ENV_LFO = 3;

constexpr double CLOCK_NTSC_HZ = 1000000.0;
constexpr double CLOCK_PAL_HZ = 985248.0;

constexpr bool HasFeature(std::uint32_t features, SIDFeatureFlags flag) {
    return (features & static_cast<std::uint32_t>(flag)) != 0;
}

}  // namespace

void SIDLiveSynthesizer::ResetRegCache() {
    sidRegCache_.fill(-1);
}

void SIDLiveSynthesizer::WriteReg(Hardware::SID& sid, std::uint8_t reg, std::uint8_t val, bool force) {
    reg &= 0x1FU;
    if (force || reg >= 25U || sidRegCache_.at(reg) != static_cast<int>(val)) {
        if (reg < 25U) {
            sidRegCache_.at(reg) = static_cast<int>(val);
        }
        sid.Write(reg, val);
    }
}

std::uint16_t SIDLiveSynthesizer::NoteToSIDFreq(double midiNote) const {
    const double sidClock = isNTSC_ ? CLOCK_NTSC_HZ : CLOCK_PAL_HZ;
    const double hz = 440.0 * std::pow(2.0, (midiNote - 69.0) / 12.0);
    const double freq = std::round((hz * 16777216.0) / sidClock);
    const double clamped = std::clamp(freq, 0.0, 65535.0);
    return static_cast<std::uint16_t>(clamped);
}

std::uint16_t SIDLiveSynthesizer::FreqHzToCutoffDAC(double hz, Hardware::SIDModel model) const {
    if (!isNTSC_ && hz < -1.0) {
        return 0;
    }
    const double safeHz = std::max(0.0, hz);
    int dac = 0;
    if (model == Hardware::SIDModel::MOS6581) {
        dac = static_cast<int>(2047.0 * std::pow(safeHz / 12500.0, 0.4));
    } else {
        dac = static_cast<int>((safeHz / 12500.0) * 2047.0);
    }
    return static_cast<std::uint16_t>(std::clamp(dac, 0, 2047));
}

int SIDLiveSynthesizer::ComputePriority(int note, int channel, MIDITrackRole role, int mainChannel,
                                        int bassChannel) const {
    if (!isNTSC_ && note < -128) {
        return 0;
    }
    const MIDITrackRole effectiveRole =
        MIDIVoiceAllocator::ResolveTrackRole(role, channel, mainChannel, bassChannel);
    return MIDIVoiceAllocator::ComputeNotePriority(note, effectiveRole, false, channel);
}

int SIDLiveSynthesizer::AllocateVoice(int note, int channel, double nowSec, std::uint32_t features,
                                     MIDITrackRole role, int mainChannel, int bassChannel) {
    const MIDITrackRole effectiveRole =
        MIDIVoiceAllocator::ResolveTrackRole(role, channel, mainChannel, bassChannel);
    const bool isPerc = (channel == 9 || effectiveRole == MIDITrackRole::Percussion);

    if (isPerc) {
        int activePerc = 0;
        bool melOrBassActive = false;
        for (const auto& v : voices_) {
            if (v.active && !v.released && (v.channel == 9 || v.role == MIDITrackRole::Percussion)) {
                ++activePerc;
            }
            if (v.active && (v.role == MIDITrackRole::Melody || v.role == MIDITrackRole::Bass)) {
                melOrBassActive = true;
            }
        }
        if (activePerc >= 1 && melOrBassActive) {
            return -1;
        }
    }

    const bool wantsMod = HasFeature(features, SIDFeatureFlags::HardSync) ||
                          HasFeature(features, SIDFeatureFlags::RingMod);
    int bestInactive = -1;
    int bestInactiveRank = -1;
    for (int i = 0; i < 3; ++i) {
        const auto& v = voices_.at(static_cast<std::size_t>(i));
        if (v.active) {
            continue;
        }
        int rank = 0;
        if (!v.isModulator) {
            rank += 4;
            if (wantsMod) {
                const auto& prev = voices_.at(static_cast<std::size_t>(PrevVoiceIdx(i)));
                if (!prev.active && !prev.isModulator) {
                    rank += 2;
                }
            }
        }
        if (v.channel == channel) {
            rank += 1;
        }
        if (rank > bestInactiveRank) {
            bestInactiveRank = rank;
            bestInactive = i;
        }
    }

    int chosenIdx = bestInactive;
    if (chosenIdx == -1) {
        const int incomingPrio = ComputePriority(note, channel, effectiveRole, mainChannel, bassChannel);
        int bestScore = std::numeric_limits<int>::max();

        for (int i = 0; i < 3; ++i) {
            const auto& v = voices_.at(static_cast<std::size_t>(i));
            int effScore = 0;
            if (v.released) {
                if ((v.role == MIDITrackRole::Melody || v.role == MIDITrackRole::Bass) && v.releaseTimerSec < 0.120) {
                    if (incomingPrio < 5000) {
                        continue;
                    }
                }
                effScore = v.priorityScore - 30000;
            } else {
                effScore = v.priorityScore;
                if ((nowSec - v.startTimeSec) < 0.05) {
                    effScore += 5000;
                }
                if (v.channel == channel) {
                    effScore -= 2000;
                }
            }

            if (v.released || incomingPrio > v.priorityScore) {
                if (effScore < bestScore) {
                    bestScore = effScore;
                    chosenIdx = i;
                }
            }
        }

        if (chosenIdx == -1) {
            return -1;
        }
    }

    return chosenIdx;
}

void SIDLiveSynthesizer::ReleaseModulator(Hardware::SID& sid, int modIdx) {
    if (modIdx < 0 || modIdx >= 3) {
        return;
    }
    ActiveSIDVoice& mod = voices_.at(static_cast<std::size_t>(modIdx));
    if (!mod.isModulator) {
        return;
    }
    mod.isModulator = false;
    const auto modBase = static_cast<std::uint8_t>(modIdx * 7);
    WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_LO), 0x00, true);
    WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_HI), 0x00, true);
    WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_CTRL), 0x00, true);
}

void SIDLiveSynthesizer::DisengageModulation(Hardware::SID& sid, int slaveIdx) {
    if (slaveIdx < 0 || slaveIdx >= 3) {
        return;
    }
    ActiveSIDVoice& slave = voices_.at(static_cast<std::size_t>(slaveIdx));
    if (!slave.active || (!slave.syncActive && !slave.ringActive)) {
        return;
    }
    const bool wasSync = slave.syncActive;
    slave.syncActive = false;
    slave.ringActive = false;
    slave.modUsesDedicated = false;
    slave.syncSweepSemitones = 0.0;
    slave.waveMask = static_cast<std::uint8_t>(slave.waveMask & ~(SID_WAVE_SYNC | SID_WAVE_RING));

    const auto slaveBase = static_cast<std::uint8_t>(slaveIdx * 7);
    const std::uint8_t gateBit = slave.released ? 0 : SID_WAVE_GATE;
    WriteReg(sid, static_cast<std::uint8_t>(slaveBase + REG_CTRL),
             static_cast<std::uint8_t>(slave.waveMask | gateBit), true);
    if (wasSync && slave.note >= 0) {
        const std::uint16_t freq = std::max<std::uint16_t>(1U, NoteToSIDFreq(static_cast<double>(slave.note)));
        WriteReg(sid, static_cast<std::uint8_t>(slaveBase + REG_FREQ_LO),
                 static_cast<std::uint8_t>(freq & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(slaveBase + REG_FREQ_HI),
                 static_cast<std::uint8_t>((freq >> 8U) & 0xFFU));
    }
}

void SIDLiveSynthesizer::UpdateFilterRouting(Hardware::SID& sid) {
    int ownerIdx = -1;
    int bestPrio = std::numeric_limits<int>::min();
    for (int i = 0; i < 3; ++i) {
        const auto& v = voices_.at(static_cast<std::size_t>(i));
        if (v.active && v.filterEnabled && v.priorityScore > bestPrio) {
            bestPrio = v.priorityScore;
            ownerIdx = i;
        }
    }

    int currVol = sidRegCache_.at(REG_MODE_VOL);
    if (currVol == -1) {
        currVol = 0x0F;
    }
    const auto vol = static_cast<std::uint8_t>(static_cast<std::uint8_t>(currVol) & 0x0FU);

    if (ownerIdx == -1) {
        WriteReg(sid, REG_RESON_FILT, 0x00);
        WriteReg(sid, REG_MODE_VOL, vol);
        return;
    }

    const auto& owner = voices_.at(static_cast<std::size_t>(ownerIdx));
    auto filtRoute = static_cast<std::uint8_t>(1U << static_cast<unsigned>(ownerIdx));
    int routedCount = 1;
    for (int i = 0; i < 3; ++i) {
        if (i == ownerIdx) {
            continue;
        }
        const auto& v = voices_.at(static_cast<std::size_t>(i));
        if (v.active && v.filterEnabled && v.filterMode == owner.filterMode &&
            std::abs(v.cutoffBaseHz - owner.cutoffBaseHz) < 1.0 &&
            v.filterEnvType == owner.filterEnvType) {
            filtRoute |= static_cast<std::uint8_t>(1U << static_cast<unsigned>(i));
            ++routedCount;
        }
    }

    std::uint8_t res =
        (routedCount > 1) ? std::min<std::uint8_t>(owner.filterRes, 0x30U) : owner.filterRes;
    if (sid.GetModel() == Hardware::SIDModel::MOS6581 && owner.cutoffBaseHz > 8000.0) {
        res = 0x10U;
    }
    WriteReg(sid, REG_RESON_FILT, static_cast<std::uint8_t>((res & 0xF0U) | filtRoute));
    WriteReg(sid, REG_MODE_VOL, static_cast<std::uint8_t>((owner.filterMode & 0x70U) | vol));
}

void SIDLiveSynthesizer::ConfigureVoiceModulation(Hardware::SID& sid, ActiveSIDVoice& v, int voiceIdx,
                                                  int channel, int program, int note, std::uint32_t features,
                                                  std::uint8_t customWaveOverride) {
    if (v.modUsesDedicated) {
        ReleaseModulator(sid, PrevVoiceIdx(voiceIdx));
    }
    v.syncActive = false;
    v.ringActive = false;
    v.modUsesDedicated = false;
    v.syncSweepSemitones = 0.0;
    const int nextIdx = NextVoiceIdx(voiceIdx);
    const auto& nextVoice = voices_.at(static_cast<std::size_t>(nextIdx));
    if (v.isModulator) {
        v.isModulator = false;
        DisengageModulation(sid, nextIdx);
    } else if (nextVoice.active && (nextVoice.syncActive || nextVoice.ringActive)) {
        DisengageModulation(sid, nextIdx);
    }

    const bool allowAutoMod = (program < 128);
    const bool wantsSync = (allowAutoMod && HasFeature(features, SIDFeatureFlags::HardSync)) ||
                           ((customWaveOverride & SID_WAVE_SYNC) != 0);
    const bool wantsRing =
        (allowAutoMod && HasFeature(features, SIDFeatureFlags::RingMod) && !wantsSync) ||
        ((customWaveOverride & SID_WAVE_RING) != 0);

    const bool isMetallicRing = (channel == 9) || (program == 14) || (program == 15) ||
                                (program >= 96 && program <= 103) || (program >= 112 && program <= 119);
    v.ringModOffset = isMetallicRing ? 6 : -12;

    if (!wantsSync && !wantsRing) {
        return;
    }

    const int modIdx = PrevVoiceIdx(voiceIdx);
    ActiveSIDVoice& mod = voices_.at(static_cast<std::size_t>(modIdx));
    const auto modBase = static_cast<std::uint8_t>(modIdx * 7);

    if (!mod.active && !mod.isModulator) {
        mod.isModulator = true;
        WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_AD), 0x00, true);
        WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_SR), 0x00, true);
        WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_CTRL), SID_WAVE_TEST, true);
        if (wantsSync) {
            const std::uint16_t modFreq =
                std::max<std::uint16_t>(1U, NoteToSIDFreq(static_cast<double>(note)));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_LO),
                     static_cast<std::uint8_t>(modFreq & 0xFFU));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_HI),
                     static_cast<std::uint8_t>((modFreq >> 8U) & 0xFFU));
            v.syncActive = true;
            v.modUsesDedicated = true;
            v.syncSweepSemitones = (program == 62 || program == 63) ? 7.0 : 12.0;
        } else {
            const int modNote = std::clamp(note + v.ringModOffset, 12, 115);
            const std::uint16_t modFreq =
                std::max<std::uint16_t>(1U, NoteToSIDFreq(static_cast<double>(modNote)));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_LO),
                     static_cast<std::uint8_t>(modFreq & 0xFFU));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_HI),
                     static_cast<std::uint8_t>((modFreq >> 8U) & 0xFFU));
            v.ringActive = true;
            v.modUsesDedicated = true;
        }
    } else if (mod.active && !mod.released && mod.note >= 0) {
        if (wantsSync) {
            const int diff = note - mod.note;
            if (note >= mod.note && (diff == 0 || diff == 12 || diff == 24) && mod.channel != 9) {
                v.syncActive = true;
                v.modUsesDedicated = false;
                v.syncSweepSemitones = 7.0;
            }
        } else {
            const int interval = (((note - mod.note) % 12) + 12) % 12;
            if (isMetallicRing || (mod.channel != 9 && (interval == 0 || interval == 7))) {
                v.ringActive = true;
                v.modUsesDedicated = false;
            }
        }
    }
}

void SIDLiveSynthesizer::ProgramVoiceOscillatorAndEnv(Hardware::SID& sid, ActiveSIDVoice& v, int voiceIdx,
                                                      int note, const SIDPatchParams& params,
                                                      std::uint8_t effectiveSr, std::uint8_t effWave,
                                                      bool wantsTest) {
    const auto base = static_cast<std::uint8_t>(voiceIdx * 7);
    const std::uint8_t restartCtrl =
        (v.syncActive || v.ringActive || wantsTest) ? SID_WAVE_TEST : effWave;
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_CTRL), restartCtrl, true);
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_AD), 0x00, true);
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_SR), 0x00, true);

    if (HasFeature(params.features, SIDFeatureFlags::KickSlide)) {
        const std::uint16_t startFreq = NoteToSIDFreq(static_cast<double>(note + 12));
        v.kickSlideStep = 1;
        v.kickBaseFreqHi = static_cast<std::uint16_t>((startFreq >> 8U) & 0xFFU);
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_LO), static_cast<std::uint8_t>(startFreq & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_HI),
                 static_cast<std::uint8_t>((startFreq >> 8U) & 0xFFU));
    } else {
        const double targetNote = v.syncActive ? (static_cast<double>(note) + v.syncSweepSemitones)
                                               : static_cast<double>(note);
        const std::uint16_t freq = std::max<std::uint16_t>(1U, NoteToSIDFreq(targetNote));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_LO), static_cast<std::uint8_t>(freq & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_HI), static_cast<std::uint8_t>((freq >> 8U) & 0xFFU));
    }
    sid.Clock(10U);
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_AD), params.attackDecay, true);
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_SR), effectiveSr, true);

    if ((effWave & (SID_WAVE_PULSE | SID_WAVE_TEST)) != 0) {
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_PW_LO), static_cast<std::uint8_t>(params.pulseWidth & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_PW_HI),
                 static_cast<std::uint8_t>((params.pulseWidth >> 8U) & 0x0FU));
    }
}

void SIDLiveSynthesizer::ConfigureVoiceFilter(Hardware::SID& sid, ActiveSIDVoice& v, int voiceIdx,
                                              int velocity, std::uint32_t features) {
    const bool hasFilt = HasFeature(features, SIDFeatureFlags::BassFilter) ||
                         HasFeature(features, SIDFeatureFlags::VelocityFilter) ||
                         HasFeature(features, SIDFeatureFlags::FilterPluck) ||
                         HasFeature(features, SIDFeatureFlags::FilterBrass) ||
                         HasFeature(features, SIDFeatureFlags::LeadFilter) ||
                         HasFeature(features, SIDFeatureFlags::PadFilter) ||
                         HasFeature(features, SIDFeatureFlags::FilterHP) ||
                         HasFeature(features, SIDFeatureFlags::FilterBP) ||
                         HasFeature(features, SIDFeatureFlags::FilterLFO);

    if (!hasFilt) {
        v.filterEnabled = false;
        v.filterMode = FILT_LP;
        v.filterRes = 0x30;
        v.cutoffBaseHz = 1000.0;
        v.filterSweepAmount = 0.0;
        v.filterEnvDurSec = 0.15;
        v.filterEnvTimerSec = 0.0;
        v.filterEnvType = ENV_NONE;
        UpdateFilterRouting(sid);
        return;
    }

    v.filterEnabled = true;
    if (HasFeature(features, SIDFeatureFlags::FilterHP)) {
        v.filterMode = FILT_HP;
    } else if (HasFeature(features, SIDFeatureFlags::FilterBP)) {
        v.filterMode = FILT_BP;
    } else {
        v.filterMode = FILT_LP;
    }

    if (HasFeature(features, SIDFeatureFlags::BassFilter) ||
        HasFeature(features, SIDFeatureFlags::LeadFilter)) {
        v.filterRes = 0x50;
    } else if (HasFeature(features, SIDFeatureFlags::FilterBP)) {
        v.filterRes = 0x40;
    } else {
        v.filterRes = 0x30;
    }

    const double velNorm = static_cast<double>(std::clamp(velocity, 0, 127)) / 127.0;
    if (HasFeature(features, SIDFeatureFlags::FilterPluck)) {
        v.cutoffBaseHz = 800.0;
        v.filterSweepAmount = 2500.0 + (velNorm * 1000.0);
        v.filterEnvDurSec = 0.15;
        v.filterEnvType = ENV_PLUCK;
    } else if (HasFeature(features, SIDFeatureFlags::FilterBrass)) {
        v.cutoffBaseHz = 800.0;
        v.filterSweepAmount = 2000.0;
        v.filterEnvDurSec = 0.25;
        v.filterEnvType = ENV_SWELL;
    } else if (HasFeature(features, SIDFeatureFlags::FilterBP)) {
        v.cutoffBaseHz = 1200.0;
        v.filterSweepAmount = 2000.0;
        v.filterEnvDurSec = 0.10;
        v.filterEnvType = ENV_PLUCK;
    } else if (HasFeature(features, SIDFeatureFlags::FilterHP)) {
        v.cutoffBaseHz = 5000.0;
        v.filterSweepAmount = 0.0;
        v.filterEnvDurSec = 0.10;
        v.filterEnvType = ENV_NONE;
    } else if (HasFeature(features, SIDFeatureFlags::BassFilter)) {
        v.cutoffBaseHz = 800.0;
        v.filterSweepAmount = 2500.0 + (velNorm * 1000.0);
        v.filterEnvDurSec = 0.15;
        v.filterEnvType = ENV_PLUCK;
    } else if (HasFeature(features, SIDFeatureFlags::LeadFilter) ||
               HasFeature(features, SIDFeatureFlags::PadFilter)) {
        v.cutoffBaseHz =
            HasFeature(features, SIDFeatureFlags::LeadFilter) ? 2000.0 : 1500.0;
        if (HasFeature(features, SIDFeatureFlags::VelocityFilter)) {
            v.cutoffBaseHz += velNorm * 1500.0;
        }
        v.filterSweepAmount = 0.0;
        v.filterEnvDurSec = 0.15;
        v.filterEnvType =
            HasFeature(features, SIDFeatureFlags::FilterLFO) ? ENV_LFO : ENV_NONE;
    } else if (HasFeature(features, SIDFeatureFlags::VelocityFilter)) {
        v.cutoffBaseHz = 300.0 + (velNorm * 6000.0);
        v.filterSweepAmount = 0.0;
        v.filterEnvDurSec = 0.15;
        v.filterEnvType =
            HasFeature(features, SIDFeatureFlags::FilterLFO) ? ENV_LFO : ENV_NONE;
    } else {
        v.cutoffBaseHz = 1000.0;
        v.filterSweepAmount = 0.0;
        v.filterEnvDurSec = 0.15;
        v.filterEnvType =
            HasFeature(features, SIDFeatureFlags::FilterLFO) ? ENV_LFO : ENV_NONE;
    }
    v.filterEnvTimerSec = 0.0;

    bool isFilterOwner = true;
    for (const auto& other : voices_) {
        if (other.active && other.filterEnabled && other.index != voiceIdx &&
            other.priorityScore > v.priorityScore) {
            isFilterOwner = false;
            break;
        }
    }
    if (isFilterOwner) {
        double initialHz = v.cutoffBaseHz;
        if (v.filterEnvType == ENV_PLUCK) {
            initialHz += v.filterSweepAmount;
        }
        initialHz = std::clamp(initialHz, 30.0, 12000.0);
        const std::uint16_t dacVal = FreqHzToCutoffDAC(initialHz, sid.GetModel());
        WriteReg(sid, REG_CUTOFF_LO, static_cast<std::uint8_t>(dacVal & 0x07U));
        WriteReg(sid, REG_CUTOFF_HI, static_cast<std::uint8_t>((dacVal >> 3U) & 0xFFU));
    }
    UpdateFilterRouting(sid);
}

void SIDLiveSynthesizer::TriggerVoiceNoteOn(Hardware::SID& sid, int voiceIdx, int channel, int program, int note,
                                            int velocity, double nowSec, MIDITrackRole role, int mainChannel,
                                            int bassChannel, std::uint8_t customWaveOverride) {
    if (voiceIdx < 0 || voiceIdx >= 3) {
        return;
    }

    const SIDPatchParams params =
        MIDISoundBank::GetInstrumentParams(program, channel, note, velocity, sid.GetModel(), customWaveOverride);
    const MIDITrackRole effectiveRole =
        MIDIVoiceAllocator::ResolveTrackRole(role, channel, mainChannel, bassChannel);

    std::uint8_t effectiveSr = params.effectiveSustainRelease;
    if (effectiveRole == MIDITrackRole::Harmony && channel != 9 && program < 128) {
        const int susNibble = std::clamp(((static_cast<int>(effectiveSr) >> 4) & 0x0F) - 2, 4, 12);
        effectiveSr = static_cast<std::uint8_t>((static_cast<unsigned int>(susNibble) << 4U) |
                                                (effectiveSr & 0x0FU));
    }

    ActiveSIDVoice& v = voices_.at(static_cast<std::size_t>(voiceIdx));
    ConfigureVoiceModulation(sid, v, voiceIdx, channel, program, note, params.features, customWaveOverride);

    const bool wantsTest = HasFeature(params.features, SIDFeatureFlags::TestReset) ||
                           ((customWaveOverride & SID_WAVE_TEST) != 0);

    auto effWave = static_cast<std::uint8_t>(
        params.waveMask & ~(SID_WAVE_SYNC | SID_WAVE_RING | SID_WAVE_TEST | SID_WAVE_GATE));
    if (v.syncActive) {
        effWave = static_cast<std::uint8_t>(effWave | SID_WAVE_SYNC);
    }
    if (v.ringActive) {
        effWave = static_cast<std::uint8_t>(effWave | SID_WAVE_RING | SID_WAVE_TRI);
    }

    v.index = voiceIdx;
    v.note = note;
    v.channel = channel;
    v.program = program;
    v.role = effectiveRole;
    v.startTimeSec = nowSec;
    v.active = true;
    v.released = false;
    v.releaseTimerSec = 0.0;
    v.noteId = 0;
    v.maxReleaseTimeSec = SID_RELEASE_TIMES.at(static_cast<std::size_t>(effectiveSr & 0x0FU));
    v.priorityScore = ComputePriority(note, channel, effectiveRole, mainChannel, bassChannel);
    v.waveMask = effWave;
    v.pulseWidth = params.pulseWidth;
    v.pwmDir = 1;
    v.features = params.features;
    v.isModulator = false;
    v.lfoCounter = 0;
    v.kickSlideStep = 0;
    v.kickBaseFreqHi = 0;

    ProgramVoiceOscillatorAndEnv(sid, v, voiceIdx, note, params, effectiveSr, effWave, wantsTest);
    ConfigureVoiceFilter(sid, v, voiceIdx, velocity, params.features);

    const auto base = static_cast<std::uint8_t>(voiceIdx * 7);
    const auto modBase = static_cast<std::uint8_t>(PrevVoiceIdx(voiceIdx) * 7);
    const auto ctrlVal = static_cast<std::uint8_t>(effWave | SID_WAVE_GATE);
    if (v.modUsesDedicated) {
        WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_CTRL), 0x00, true);
    }
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_CTRL), ctrlVal, true);
}

void SIDLiveSynthesizer::TriggerVoiceNoteOff(Hardware::SID& sid, int voiceIdx) {
    if (voiceIdx < 0 || voiceIdx >= 3) {
        return;
    }
    ActiveSIDVoice& v = voices_.at(static_cast<std::size_t>(voiceIdx));
    if (!v.active || v.released) {
        return;
    }
    v.released = true;
    v.releaseTimerSec = 0.0;
    v.noteId = 0;

    const auto base = static_cast<std::uint8_t>(voiceIdx * 7);
    const auto ctrlVal = static_cast<std::uint8_t>(v.waveMask & ~SID_WAVE_GATE);
    WriteReg(sid, static_cast<std::uint8_t>(base + REG_CTRL), ctrlVal);
}

void SIDLiveSynthesizer::TriggerVoiceNoteOffByNoteId(Hardware::SID& sid, std::uint32_t noteId) {
    for (auto& v : voices_) {
        if (v.active && !v.released && v.noteId == noteId) {
            TriggerVoiceNoteOff(sid, v.index);
            break;
        }
    }
}

bool SIDLiveSynthesizer::AdvanceReleasedVoice(Hardware::SID& sid, ActiveSIDVoice& v, double stepSec) {
    v.releaseTimerSec += stepSec;
    if (v.releaseTimerSec < v.maxReleaseTimeSec) {
        return false;
    }
    if (v.modUsesDedicated) {
        ReleaseModulator(sid, PrevVoiceIdx(v.index));
    }
    v.syncActive = false;
    v.ringActive = false;
    v.modUsesDedicated = false;
    v.syncSweepSemitones = 0.0;
    v.active = false;
    v.released = false;
    v.filterEnabled = false;
    v.filterEnvType = ENV_NONE;
    auto& nxt = voices_.at(static_cast<std::size_t>(NextVoiceIdx(v.index)));
    if (nxt.active && (nxt.syncActive || nxt.ringActive) && !nxt.modUsesDedicated) {
        v.isModulator = true;
        nxt.modUsesDedicated = true;
        WriteReg(sid, static_cast<std::uint8_t>((v.index * 7) + REG_CTRL), 0x00);
    }
    UpdateFilterRouting(sid);
    return true;
}

void SIDLiveSynthesizer::StepVoicePitchAndModulation(Hardware::SID& sid, ActiveSIDVoice& v, double stepSec,
                                                     int mainChannel) {
    constexpr std::array<int, 3> KICK_OFFSETS = {2, 4, 8};
    const auto base = static_cast<std::uint8_t>(v.index * 7);

    if (HasFeature(v.features, SIDFeatureFlags::KickSlide) && v.kickSlideStep > 0) {
        if (v.kickSlideStep <= 3) {
            const int offset = KICK_OFFSETS.at(static_cast<std::size_t>(v.kickSlideStep - 1));
            const int nextHi = std::clamp(static_cast<int>(v.kickBaseFreqHi) - offset, 0, 255);
            WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_HI), static_cast<std::uint8_t>(nextHi));
            ++v.kickSlideStep;
            if (v.kickSlideStep > 3) {
                v.kickSlideStep = 0;
            }
        }
    }

    ++v.lfoCounter;
    if ((v.lfoCounter % 4) != 0 || v.released) {
        return;
    }

    double vibSemitones = 0.0;
    bool hasVibrato = false;
    if (HasFeature(v.features, SIDFeatureFlags::Vibrato) && v.lfoCounter >= 8) {
        if (v.role == MIDITrackRole::Melody || v.channel == mainChannel || mainChannel < 0) {
            bool isHighest = true;
            for (const auto& other : voices_) {
                if (other.active && other.index != v.index && other.channel == v.channel && other.note > v.note) {
                    isHighest = false;
                    break;
                }
            }
            if (isHighest) {
                vibSemitones = std::sin(static_cast<double>(v.lfoCounter / 4) * 0.5) * 0.15;
                hasVibrato = true;
            }
        }
    }

    if (v.syncActive) {
        v.syncSweepSemitones = std::max(2.0, v.syncSweepSemitones - (stepSec * 4.0) * 36.0);
        double shimmer = 0.0;
        if (v.syncSweepSemitones <= 2.5) {
            shimmer = 0.75 * std::sin(static_cast<double>(v.lfoCounter / 4) * 0.45);
        }
        const std::uint16_t freq = std::max<std::uint16_t>(
            1U, NoteToSIDFreq(static_cast<double>(v.note) + vibSemitones + v.syncSweepSemitones + shimmer));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_LO),
                 static_cast<std::uint8_t>(freq & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_HI),
                 static_cast<std::uint8_t>((freq >> 8U) & 0xFFU));
        if (v.modUsesDedicated && hasVibrato) {
            const auto modBase = static_cast<std::uint8_t>(PrevVoiceIdx(v.index) * 7);
            const std::uint16_t modFreq =
                std::max<std::uint16_t>(1U, NoteToSIDFreq(static_cast<double>(v.note) + vibSemitones));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_LO),
                     static_cast<std::uint8_t>(modFreq & 0xFFU));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_HI),
                     static_cast<std::uint8_t>((modFreq >> 8U) & 0xFFU));
        }
    } else if (hasVibrato) {
        const std::uint16_t freq = NoteToSIDFreq(static_cast<double>(v.note) + vibSemitones);
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_LO),
                 static_cast<std::uint8_t>(freq & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_HI),
                 static_cast<std::uint8_t>((freq >> 8U) & 0xFFU));
        if (v.ringActive && v.modUsesDedicated) {
            const auto modBase = static_cast<std::uint8_t>(PrevVoiceIdx(v.index) * 7);
            const int modNote = std::clamp(v.note + v.ringModOffset, 12, 115);
            const std::uint16_t modFreq =
                std::max<std::uint16_t>(1U, NoteToSIDFreq(static_cast<double>(modNote) + vibSemitones));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_LO),
                     static_cast<std::uint8_t>(modFreq & 0xFFU));
            WriteReg(sid, static_cast<std::uint8_t>(modBase + REG_FREQ_HI),
                     static_cast<std::uint8_t>((modFreq >> 8U) & 0xFFU));
        }
    }

    if (HasFeature(v.features, SIDFeatureFlags::PWMSweep)) {
        int curPw = static_cast<int>(v.pulseWidth) + (128 * v.pwmDir);
        if (curPw > 0x0E00) {
            curPw = 0x0E00;
            v.pwmDir = -1;
        } else if (curPw < 0x0200) {
            curPw = 0x0200;
            v.pwmDir = 1;
        }
        v.pulseWidth = static_cast<std::uint16_t>(curPw);
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_PW_LO),
                 static_cast<std::uint8_t>(v.pulseWidth & 0xFFU));
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_PW_HI),
                 static_cast<std::uint8_t>((v.pulseWidth >> 8U) & 0x0FU));
    }
}

void SIDLiveSynthesizer::StepFilterEnvelopeAndLFO(Hardware::SID& sid) {
    ActiveSIDVoice* filterOwner = nullptr;
    for (auto& v : voices_) {
        if (v.active && !v.released && v.filterEnabled) {
            if (filterOwner == nullptr || v.priorityScore > filterOwner->priorityScore) {
                filterOwner = &v;
            }
        }
    }
    if (filterOwner == nullptr || (filterOwner->lfoCounter % 4) != 0) {
        return;
    }
    if (filterOwner->filterEnvType == ENV_NONE &&
        !HasFeature(filterOwner->features, SIDFeatureFlags::FilterLFO)) {
        return;
    }

    double hz = filterOwner->cutoffBaseHz;
    if (filterOwner->filterEnvType == ENV_PLUCK) {
        const double t = std::min(1.0, filterOwner->filterEnvTimerSec /
                                           std::max(0.01, filterOwner->filterEnvDurSec));
        const double decay = (1.0 - t) * (1.0 - t);
        hz = filterOwner->cutoffBaseHz + (filterOwner->filterSweepAmount * decay);
        if (filterOwner->filterEnvTimerSec >= filterOwner->filterEnvDurSec) {
            filterOwner->filterEnvType = ENV_NONE;
        }
    } else if (filterOwner->filterEnvType == ENV_SWELL) {
        const double t = std::min(1.0, filterOwner->filterEnvTimerSec /
                                           std::max(0.01, filterOwner->filterEnvDurSec));
        hz = filterOwner->cutoffBaseHz + (filterOwner->filterSweepAmount * t);
        if (filterOwner->filterEnvTimerSec >= filterOwner->filterEnvDurSec) {
            filterOwner->filterEnvType = ENV_NONE;
        }
    }
    if (filterOwner->filterEnvType == ENV_LFO ||
        HasFeature(filterOwner->features, SIDFeatureFlags::FilterLFO)) {
        const double lfoStep = static_cast<double>(filterOwner->lfoCounter / 4);
        hz *= 1.0 + (0.25 * std::sin(lfoStep * 0.4));
    }
    hz = std::clamp(hz, 30.0, 12000.0);
    const std::uint16_t dacVal = FreqHzToCutoffDAC(hz, sid.GetModel());
    WriteReg(sid, REG_CUTOFF_LO, static_cast<std::uint8_t>(dacVal & 0x07U));
    WriteReg(sid, REG_CUTOFF_HI, static_cast<std::uint8_t>((dacVal >> 3U) & 0xFFU));
}

void SIDLiveSynthesizer::StepModulationEffects(Hardware::SID& sid, double stepSec, int mainChannel) {
    for (auto& v : voices_) {
        if (!v.active) {
            continue;
        }
        if (v.released && AdvanceReleasedVoice(sid, v, stepSec)) {
            continue;
        }
        if (v.filterEnabled) {
            v.filterEnvTimerSec += stepSec;
        }
        StepVoicePitchAndModulation(sid, v, stepSec, mainChannel);
    }

    StepFilterEnvelopeAndLFO(sid);
}

void SIDLiveSynthesizer::AllNotesOff(Hardware::SID& sid) {
    for (int i = 0; i < 3; ++i) {
        auto& v = voices_.at(static_cast<std::size_t>(i));
        v.active = false;
        v.released = false;
        v.releaseTimerSec = 0.0;
        v.noteId = 0;
        v.isModulator = false;
        v.syncActive = false;
        v.ringActive = false;
        v.modUsesDedicated = false;
        v.syncSweepSemitones = 0.0;
        v.kickSlideStep = 0;
        v.filterEnabled = false;
        v.filterEnvType = ENV_NONE;
        const auto base = static_cast<std::uint8_t>(i * 7);
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_LO), 0x00, true);
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_FREQ_HI), 0x00, true);
        WriteReg(sid, static_cast<std::uint8_t>(base + REG_CTRL), 0x00, true);
    }
}

void SIDLiveSynthesizer::ReleaseAllActiveVoices() {
    for (auto& v : voices_) {
        if (v.active && !v.released) {
            v.released = true;
            v.releaseTimerSec = 0.0;
        }
    }
}

void SIDLiveSynthesizer::Reset() {
    sidRegCache_.fill(-1);
    for (auto& v : voices_) {
        v.noteId = 0;
    }
}

bool SIDLiveSynthesizer::AnyVoiceActive() const {
    return voices_[0].active || voices_[1].active || voices_[2].active;
}

}  // namespace GUI::MIDI
