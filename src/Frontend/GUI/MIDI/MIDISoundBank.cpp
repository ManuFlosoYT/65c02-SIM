#include "Frontend/GUI/MIDI/MIDISoundBank.h"
#include "Frontend/GUI/MIDI/MIDISoundBankLoader.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace GUI::MIDI {

namespace {

SoundBankStorage& GetStorage() {
    static SoundBankStorage storage;
    return storage;
}

constexpr int MAX_MELODIC_PROGRAMS = 131;
constexpr int MELODIC_SLOTS = MAX_MELODIC_PROGRAMS + 1;
constexpr int MAX_DRUM_NOTES = 128;
constexpr int DRUM_SLOTS = MAX_DRUM_NOTES + 1;
constexpr int NUM_CHIPS = 2;
constexpr int NUM_SUS_LEVELS = 12;

struct FlatSoundBankTables {
    std::array<std::array<std::array<SIDPatchParams, NUM_SUS_LEVELS>, NUM_CHIPS>, MELODIC_SLOTS> melodic{};
    std::array<std::array<SIDPatchParams, NUM_CHIPS>, DRUM_SLOTS> drum{};
    std::array<bool, MAX_MELODIC_PROGRAMS> hasMelodicPreset{};
};

FlatSoundBankTables& GetFlatTables() {
    static FlatSoundBankTables tables;
    return tables;
}

SIDPatchParams MakeResolvedVariant(SIDPatchParams params, bool isDrum, int susNibble, Hardware::SIDModel chip) {
    if (!isDrum) {
        if (params.sustainReleaseBase > 0x0FU) {
            params.effectiveSustainRelease = params.sustainReleaseBase;
        } else {
            params.effectiveSustainRelease = static_cast<std::uint8_t>(
                (static_cast<unsigned int>(susNibble) << 4U) | (params.sustainReleaseBase & 0x0FU));
        }
    } else {
        params.effectiveSustainRelease = params.sustainReleaseBase;
    }

    if (chip != Hardware::SIDModel::MOS6581) {
        params.features =
            static_cast<std::uint32_t>(params.features & ~FlagBit(SIDFeatureFlags::PCMSample));
    } else if ((params.waveMask & SID_WAVE_NOISE) != 0 && params.waveMask != SID_WAVE_NOISE) {
        params.waveMask = SID_WAVE_NOISE;
    }
    return params;
}

std::string_view InternName(std::string_view name) {
    static std::deque<std::string> pool;
    for (const auto& existing : pool) {
        if (existing == name) {
            return existing;
        }
    }
    pool.emplace_back(name);
    return pool.back();
}

void RebuildFlatTables(SoundBankStorage& storage, FlatSoundBankTables& tables) {
    for (auto& preset : storage.melodicPresets) {
        preset.baseParams.name = InternName(preset.name);
    }
    for (auto& kit : storage.percussionKits) {
        kit.baseParams.name = InternName(kit.name);
    }

    SIDPatchParams fallbackParams;
    fallbackParams.name = InternName("Default Pulse");
    fallbackParams.waveMask = SID_WAVE_PULSE;
    fallbackParams.attackDecay = 0x09;
    fallbackParams.sustainReleaseBase = 0x05;
    fallbackParams.pulseWidth = 0x0800;
    fallbackParams.features = 0;

    tables.hasMelodicPreset.fill(false);
    for (int prog = 0; prog < MAX_MELODIC_PROGRAMS; ++prog) {
        const SIDPatchParams* matched = nullptr;
        for (const auto& preset : storage.melodicPresets) {
            if (prog >= preset.programStart && prog <= preset.programEnd) {
                matched = &preset.baseParams;
                break;
            }
        }
        tables.hasMelodicPreset[static_cast<std::size_t>(prog)] = (matched != nullptr);
        const SIDPatchParams& base = (matched != nullptr) ? *matched : fallbackParams;
        for (int susIdx = 0; susIdx < NUM_SUS_LEVELS; ++susIdx) {
            const int susNibble = susIdx + 4;
            tables.melodic[static_cast<std::size_t>(prog)][0][static_cast<std::size_t>(susIdx)] =
                MakeResolvedVariant(base, false, susNibble, Hardware::SIDModel::MOS8580);
            tables.melodic[static_cast<std::size_t>(prog)][1][static_cast<std::size_t>(susIdx)] =
                MakeResolvedVariant(base, false, susNibble, Hardware::SIDModel::MOS6581);
        }
    }

    for (int susIdx = 0; susIdx < NUM_SUS_LEVELS; ++susIdx) {
        const int susNibble = susIdx + 4;
        tables.melodic[MAX_MELODIC_PROGRAMS][0][static_cast<std::size_t>(susIdx)] =
            MakeResolvedVariant(fallbackParams, false, susNibble, Hardware::SIDModel::MOS8580);
        tables.melodic[MAX_MELODIC_PROGRAMS][1][static_cast<std::size_t>(susIdx)] =
            MakeResolvedVariant(fallbackParams, false, susNibble, Hardware::SIDModel::MOS6581);
    }

    const PercussionKitInfo* defaultKit = nullptr;
    for (const auto& kit : storage.percussionKits) {
        if (kit.notes.empty()) {
            defaultKit = &kit;
            break;
        }
    }
    const SIDPatchParams& drumFallback = (defaultKit != nullptr) ? defaultKit->baseParams : fallbackParams;
    for (int note = 0; note < DRUM_SLOTS; ++note) {
        const SIDPatchParams* matched = nullptr;
        if (note < MAX_DRUM_NOTES) {
            for (const auto& kit : storage.percussionKits) {
                if (kit.notes.empty()) {
                    continue;
                }
                if (std::find(kit.notes.begin(), kit.notes.end(), note) != kit.notes.end()) {
                    matched = &kit.baseParams;
                    break;
                }
            }
        }
        const SIDPatchParams& base = (matched != nullptr) ? *matched : drumFallback;
        tables.drum[static_cast<std::size_t>(note)][0] =
            MakeResolvedVariant(base, true, 0, Hardware::SIDModel::MOS8580);
        tables.drum[static_cast<std::size_t>(note)][1] =
            MakeResolvedVariant(base, true, 0, Hardware::SIDModel::MOS6581);
    }
}

void PopulateDefaultTables(SoundBankStorage& storage) {
    storage.waveformOptions = {
        {"Auto (Instrument Default)", 0},
        {"TRI (0x10)", SID_WAVE_TRI},
        {"SAW (0x20)", SID_WAVE_SAW},
        {"PULSE (0x40)", SID_WAVE_PULSE},
        {"NOISE (0x80)", SID_WAVE_NOISE},
        {"SAW+TRI (0x30)", static_cast<std::uint8_t>(SID_WAVE_SAW | SID_WAVE_TRI)},
        {"PULSE+TRI (0x50)", static_cast<std::uint8_t>(SID_WAVE_PULSE | SID_WAVE_TRI)},
        {"SAW+PULSE (0x60)", static_cast<std::uint8_t>(SID_WAVE_SAW | SID_WAVE_PULSE)},
        {"SAW+PULSE+TRI (0x70)",
         static_cast<std::uint8_t>(SID_WAVE_SAW | SID_WAVE_PULSE | SID_WAVE_TRI)},
        {"NOISE+TRI (0x90)", static_cast<std::uint8_t>(SID_WAVE_NOISE | SID_WAVE_TRI)},
        {"NOISE+SAW (0xA0)", static_cast<std::uint8_t>(SID_WAVE_NOISE | SID_WAVE_SAW)},
        {"PULSE+NOISE (0xC0)", static_cast<std::uint8_t>(SID_WAVE_PULSE | SID_WAVE_NOISE)},
    };

    const std::uint32_t fPWM = FlagBit(SIDFeatureFlags::PWMSweep);
    const std::uint32_t fVib = FlagBit(SIDFeatureFlags::Vibrato);
    const std::uint32_t fBassF = FlagBit(SIDFeatureFlags::BassFilter);
    const std::uint32_t fVelF = FlagBit(SIDFeatureFlags::VelocityFilter);
    const std::uint32_t fHP = FlagBit(SIDFeatureFlags::FilterHP);
    const std::uint32_t fBP = FlagBit(SIDFeatureFlags::FilterBP);
    const std::uint32_t fSync = FlagBit(SIDFeatureFlags::HardSync);
    const std::uint32_t fRing = FlagBit(SIDFeatureFlags::RingMod);
    const std::uint32_t fKick = FlagBit(SIDFeatureFlags::KickSlide);
    const std::uint32_t fPCM = FlagBit(SIDFeatureFlags::PCMSample);
    const std::uint32_t fSnare = FlagBit(SIDFeatureFlags::SnareMacro);
    const std::uint32_t fPluck = FlagBit(SIDFeatureFlags::FilterPluck);
    const std::uint32_t fBrass = FlagBit(SIDFeatureFlags::FilterBrass);
    const std::uint32_t fLeadF = FlagBit(SIDFeatureFlags::LeadFilter);
    const std::uint32_t fPadF = FlagBit(SIDFeatureFlags::PadFilter);
    const std::uint32_t fFLFO = FlagBit(SIDFeatureFlags::FilterLFO);
    const std::uint32_t fTest = FlagBit(SIDFeatureFlags::TestReset);

    storage.melodicPresets = {
        MakeMelodicPreset(0, 7, "Piano", SID_WAVE_PULSE, 0x09, 0x05, 0x0600, 0),
        MakeMelodicPreset(8, 13, "Chromatic Percussion", SID_WAVE_TRI, 0x05, 0x05, 0x0800, 0),
        MakeMelodicPreset(14, 15, "Tubular Bells", SID_WAVE_TRI, 0x09, 0x07, 0x0800, fRing | fTest),
        MakeMelodicPreset(16, 23, "Organ", SID_WAVE_PULSE | SID_WAVE_TRI, 0x11, 0x02, 0x0400, 0),
        MakeMelodicPreset(24, 28, "Acoustic Guitar", SID_WAVE_SAW, 0x09, 0x04, 0x0800, 0),
        MakeMelodicPreset(29, 31, "Electric/Overdrive Guitar", SID_WAVE_PULSE | SID_WAVE_SAW, 0x09,
                          0x04, 0x0800, fSync),
        MakeMelodicPreset(32, 34, "Acoustic/Electric Bass", SID_WAVE_PULSE, 0x05, 0x04, 0x0800,
                          fBassF | fVelF | fPluck | fTest),
        MakeMelodicPreset(35, 37, "Fretless/Slap Bass", SID_WAVE_SAW, 0x05, 0x04, 0x0800,
                          fBassF | fVelF | fPluck | fTest),
        MakeMelodicPreset(38, 39, "Synth Bass", SID_WAVE_TRI | SID_WAVE_PULSE, 0x05, 0x04, 0x0800,
                          fBassF | fVelF | fPluck | fPWM | fTest),
        MakeMelodicPreset(40, 47, "Strings", SID_WAVE_SAW, 0x68, 0x09, 0x0800, fPWM | fVib),
        MakeMelodicPreset(48, 55, "Ensemble", SID_WAVE_SAW | SID_WAVE_TRI, 0x88, 0x0A, 0x0800,
                          fPWM),
        MakeMelodicPreset(56, 61, "Brass", SID_WAVE_SAW, 0x25, 0x05, 0x0800, fVelF | fBrass),
        MakeMelodicPreset(62, 63, "Synth Brass", SID_WAVE_SAW, 0x25, 0x05, 0x0800,
                          fVelF | fBrass | fSync),
        MakeMelodicPreset(64, 71, "Reed", SID_WAVE_TRI | SID_WAVE_PULSE, 0x45, 0x06, 0x0800, fVib),
        MakeMelodicPreset(72, 79, "Pipe", SID_WAVE_TRI, 0x56, 0x06, 0x0800, fVib),
        MakeMelodicPreset(80, 80, "Synth Lead (Square)", SID_WAVE_PULSE | SID_WAVE_TRI, 0x05, 0x09,
                          0x0800, fPWM | fVib | fLeadF | fFLFO),
        MakeMelodicPreset(81, 81, "Synth Lead (Sawtooth)", SID_WAVE_SAW | SID_WAVE_TRI, 0x05, 0x09,
                          0x0800, fPWM | fVib | fRing | fLeadF | fFLFO),
        MakeMelodicPreset(82, 83, "Synth Lead (Other)", SID_WAVE_PULSE | SID_WAVE_TRI, 0x05, 0x09,
                          0x0800, fPWM | fVib | fLeadF | fFLFO),
        MakeMelodicPreset(84, 84, "Synth Lead (Charang)", SID_WAVE_SAW | SID_WAVE_PULSE, 0x05, 0x09,
                          0x0800, fPWM | fVib | fSync | fLeadF | fFLFO),
        MakeMelodicPreset(85, 87, "Synth Lead (Other)", SID_WAVE_PULSE | SID_WAVE_TRI, 0x05, 0x09,
                          0x0800, fPWM | fVib | fLeadF | fFLFO),
        MakeMelodicPreset(88, 95, "Synth Pad", SID_WAVE_SAW | SID_WAVE_TRI, 0xAA, 0x0A, 0x0800,
                          fPWM | fPadF | fFLFO),
        MakeMelodicPreset(96, 103, "Synth Effects", SID_WAVE_TRI | SID_WAVE_PULSE, 0x2A, 0x0A,
                          0x0800, fPWM | fRing),
        MakeMelodicPreset(104, 111, "Ethnic", SID_WAVE_TRI, 0x05, 0x06, 0x0800, 0),
        MakeMelodicPreset(112, 119, "Percussive", SID_WAVE_PULSE | SID_WAVE_TRI, 0x01, 0x04, 0x0800,
                          fRing | fTest),
        MakeMelodicPreset(120, 127, "Sound Effects", SID_WAVE_NOISE, 0x00, 0x00, 0x0800, 0),
        MakeMelodicPreset(128, 128, "APU Pulse", SID_WAVE_PULSE, 0x00, 0x00, 0x0800, 0),
        MakeMelodicPreset(129, 129, "APU Triangle", SID_WAVE_TRI, 0x00, 0x00, 0x0800, 0),
        MakeMelodicPreset(130, 130, "APU Noise", SID_WAVE_NOISE, 0x00, 0x00, 0x0800, 0),
    };

    storage.percussionKits = {
        MakePercussionKit({35, 36}, "Kick", "kick", 0.15F, SID_WAVE_TRI, 0x05, 0x00, 0x0800,
                          fKick | fPCM | fTest),
        MakePercussionKit({37, 38, 40}, "Snare", "snare", 0.15F, SID_WAVE_NOISE | SID_WAVE_TRI,
                          0x05, 0x00, 0x0800, fSnare | fPCM | fBP | fTest),
        MakePercussionKit({49, 51, 52, 53, 55, 57, 59}, "Crash & Cymbals", "crash", 0.25F,
                          SID_WAVE_NOISE, 0x0F, 0x08, 0x0800, fHP | fTest),
        MakePercussionKit({41, 43, 45, 47, 48, 50}, "Toms", "tom", 0.15F, SID_WAVE_TRI, 0x05, 0x00,
                          0x0800, fTest),
        MakePercussionKit({46}, "Open Hi-Hat", "open_hat", 0.12F, SID_WAVE_NOISE, 0x00, 0x04,
                          0x0800, fHP | fTest),
        MakePercussionKit({42, 44}, "Closed Hi-Hat", "closed_hat", 0.06F, SID_WAVE_NOISE, 0x00,
                          0x02, 0x0800, fHP | fTest),
        MakePercussionKit({56}, "Cowbell", "cowbell", 0.12F, SID_WAVE_TRI, 0x04, 0x02, 0x0800,
                          fRing | fTest),
        MakePercussionKit({}, "Generic Percussion", "default", 0.10F, SID_WAVE_NOISE, 0x05, 0x00,
                          0x0800, 0),
    };
}

}  // namespace

void MIDISoundBank::EnsureLoaded() {
    SoundBankStorage& storage = GetStorage();
    if (storage.initialized) {
        return;
    }
    storage.initialized = true;
    PopulateDefaultTables(storage);
    RebuildFlatTables(storage, GetFlatTables());

    std::error_code ec;
    if (std::filesystem::exists("tools/sid/instruments.json", ec)) {
        ReloadFromJsonFile("tools/sid/instruments.json");
    } else if (std::filesystem::exists("../tools/sid/instruments.json", ec)) {
        ReloadFromJsonFile("../tools/sid/instruments.json");
    }
}

bool MIDISoundBank::ReloadFromJsonFile(const std::string& jsonPath) {
    EnsureLoaded();
    const bool loaded = LoadSoundBankFromJson(jsonPath, GetStorage());
    if (loaded) {
        RebuildFlatTables(GetStorage(), GetFlatTables());
    }
    return loaded;
}

SIDPatchParams MIDISoundBank::GetInstrumentParams(int program, int channel, int note, int velocity,
                                                  Hardware::SIDModel chip,
                                                  std::uint8_t customWaveOverride) {
    EnsureLoaded();
    const FlatSoundBankTables& tables = GetFlatTables();
    const bool isDrum = (channel == 9);
    const std::size_t chipIdx = (chip == Hardware::SIDModel::MOS6581) ? 1U : 0U;

    const SIDPatchParams* basePtr = nullptr;
    if (isDrum) {
        const std::size_t noteIdx = (note >= 0 && note < MAX_DRUM_NOTES) ? static_cast<std::size_t>(note)
                                                                         : static_cast<std::size_t>(MAX_DRUM_NOTES);
        basePtr = &tables.drum[noteIdx][chipIdx];
    } else {
        const int clampedVel = std::clamp(velocity, 0, 127);
        const int susNibble =
            std::clamp(static_cast<int>((static_cast<double>(clampedVel) / 127.0) * 15.0), 4, 15);
        const auto susIdx = static_cast<std::size_t>(susNibble - 4);
        const std::size_t progIdx = (program >= 0 && program < MAX_MELODIC_PROGRAMS)
                                        ? static_cast<std::size_t>(program)
                                        : static_cast<std::size_t>(MAX_MELODIC_PROGRAMS);
        basePtr = &tables.melodic[progIdx][chipIdx][susIdx];
    }

    if (customWaveOverride == 0) {
        return *basePtr;
    }

    SIDPatchParams customParams = *basePtr;
    customParams.waveMask = customWaveOverride;
    if (chip == Hardware::SIDModel::MOS6581 && (customParams.waveMask & SID_WAVE_NOISE) != 0 &&
        customParams.waveMask != SID_WAVE_NOISE) {
        customParams.waveMask = SID_WAVE_NOISE;
    }
    return customParams;
}

const std::vector<MelodicPresetInfo>& MIDISoundBank::GetMelodicPresets() {
    EnsureLoaded();
    return GetStorage().melodicPresets;
}

const std::vector<PercussionKitInfo>& MIDISoundBank::GetPercussionKits() {
    EnsureLoaded();
    return GetStorage().percussionKits;
}

const std::vector<WaveformOption>& MIDISoundBank::GetWaveformOptions() {
    EnsureLoaded();
    return GetStorage().waveformOptions;
}

std::string MIDISoundBank::GetProgramName(int program) {
    EnsureLoaded();
    const FlatSoundBankTables& tables = GetFlatTables();
    if (program >= 0 && program < MAX_MELODIC_PROGRAMS &&
        tables.hasMelodicPreset[static_cast<std::size_t>(program)]) {
        return std::string{tables.melodic[static_cast<std::size_t>(program)][0][0].name};
    }
    return "Program " + std::to_string(program);
}

std::string MIDISoundBank::GetPercussionNoteName(int note) {
    EnsureLoaded();
    const FlatSoundBankTables& tables = GetFlatTables();
    const std::size_t noteIdx = (note >= 0 && note < MAX_DRUM_NOTES) ? static_cast<std::size_t>(note)
                                                                     : static_cast<std::size_t>(MAX_DRUM_NOTES);
    return std::string{tables.drum[noteIdx][0].name};
}

std::string MIDISoundBank::FormatWaveformMask(std::uint8_t waveMask) {
    if (waveMask == 0) {
        return "AUTO";
    }
    std::string result;
    const auto appendWave = [&result](const char* label) {
        if (!result.empty()) {
            result += "+";
        }
        result += label;
    };

    if ((waveMask & SID_WAVE_SAW) != 0) {
        appendWave("SAW");
    }
    if ((waveMask & SID_WAVE_PULSE) != 0) {
        appendWave("PULSE");
    }
    if ((waveMask & SID_WAVE_NOISE) != 0) {
        appendWave("NOISE");
    }
    if ((waveMask & SID_WAVE_TRI) != 0) {
        appendWave("TRI");
    }
    if ((waveMask & SID_WAVE_SYNC) != 0) {
        appendWave("SYNC");
    }
    if ((waveMask & SID_WAVE_RING) != 0) {
        appendWave("RING");
    }
    if ((waveMask & SID_WAVE_TEST) != 0) {
        appendWave("TEST");
    }

    if (result.empty()) {
        std::ostringstream oss;
        oss << "0x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
            << static_cast<int>(waveMask);
        return oss.str();
    }
    return result;
}

std::vector<std::string> MIDISoundBank::FormatFeatureList(std::uint32_t features) {
    std::vector<std::string> list;
    if ((features & FlagBit(SIDFeatureFlags::PWMSweep)) != 0) {
        list.emplace_back("pwm_sweep");
    }
    if ((features & FlagBit(SIDFeatureFlags::Vibrato)) != 0) {
        list.emplace_back("vibrato");
    }
    if ((features & FlagBit(SIDFeatureFlags::BassFilter)) != 0) {
        list.emplace_back("bass_filter");
    }
    if ((features & FlagBit(SIDFeatureFlags::VelocityFilter)) != 0) {
        list.emplace_back("velocity_filter");
    }
    if ((features & FlagBit(SIDFeatureFlags::FilterHP)) != 0) {
        list.emplace_back("filter_hp");
    }
    if ((features & FlagBit(SIDFeatureFlags::FilterBP)) != 0) {
        list.emplace_back("filter_bp");
    }
    if ((features & FlagBit(SIDFeatureFlags::HardSync)) != 0) {
        list.emplace_back("hard_sync");
    }
    if ((features & FlagBit(SIDFeatureFlags::RingMod)) != 0) {
        list.emplace_back("ring_mod");
    }
    if ((features & FlagBit(SIDFeatureFlags::KickSlide)) != 0) {
        list.emplace_back("kick_slide");
    }
    if ((features & FlagBit(SIDFeatureFlags::PCMSample)) != 0) {
        list.emplace_back("pcm_sample");
    }
    if ((features & FlagBit(SIDFeatureFlags::SnareMacro)) != 0) {
        list.emplace_back("snare_macro");
    }
    if ((features & FlagBit(SIDFeatureFlags::FilterPluck)) != 0) {
        list.emplace_back("filter_pluck");
    }
    if ((features & FlagBit(SIDFeatureFlags::FilterBrass)) != 0) {
        list.emplace_back("filter_brass");
    }
    if ((features & FlagBit(SIDFeatureFlags::LeadFilter)) != 0) {
        list.emplace_back("lead_filter");
    }
    if ((features & FlagBit(SIDFeatureFlags::PadFilter)) != 0) {
        list.emplace_back("pad_filter");
    }
    if ((features & FlagBit(SIDFeatureFlags::FilterLFO)) != 0) {
        list.emplace_back("filter_lfo");
    }
    if ((features & FlagBit(SIDFeatureFlags::TestReset)) != 0) {
        list.emplace_back("test_reset");
    }
    return list;
}

DecodedPatchInfo MIDISoundBank::DecodePatchInfo(const SIDPatchParams& patch) noexcept {
    DecodedPatchInfo info;
    info.attack = static_cast<std::uint8_t>((patch.attackDecay >> 4U) & 0x0FU);
    info.decay = static_cast<std::uint8_t>(patch.attackDecay & 0x0FU);
    info.sustain = static_cast<std::uint8_t>((patch.effectiveSustainRelease >> 4U) & 0x0FU);
    info.release = static_cast<std::uint8_t>(patch.effectiveSustainRelease & 0x0FU);
    info.pulseDutyPct = (static_cast<float>(patch.pulseWidth & 0x0FFFU) / 4095.0F) * 100.0F;
    return info;
}

std::string MIDISoundBank::FormatPatchSummary(const SIDPatchParams& patch) {
    const DecodedPatchInfo decoded = DecodePatchInfo(patch);
    const std::string waveBadge = FormatWaveformMask(patch.waveMask);
    return std::format("Wave: [{}]  ADSR: {:X}/{:X}/{:X}/{:X}  PW: 0x{:03X} ({:.1f}%)",
                       waveBadge, decoded.attack, decoded.decay, decoded.sustain, decoded.release,
                       patch.pulseWidth, decoded.pulseDutyPct);
}

}  // namespace GUI::MIDI
