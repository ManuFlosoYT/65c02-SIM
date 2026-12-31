#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "Hardware/Audio/SID.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI::MIDI {

inline constexpr std::uint8_t SID_WAVE_GATE = Hardware::SidConstants::kCtrlGate;
inline constexpr std::uint8_t SID_WAVE_SYNC = Hardware::SidConstants::kCtrlSync;
inline constexpr std::uint8_t SID_WAVE_RING = Hardware::SidConstants::kCtrlRing;
inline constexpr std::uint8_t SID_WAVE_TEST = Hardware::SidConstants::kCtrlTest;
inline constexpr std::uint8_t SID_WAVE_TRI = Hardware::SidConstants::kCtrlTriangle;
inline constexpr std::uint8_t SID_WAVE_SAW = Hardware::SidConstants::kCtrlSawtooth;
inline constexpr std::uint8_t SID_WAVE_PULSE = Hardware::SidConstants::kCtrlPulse;
inline constexpr std::uint8_t SID_WAVE_NOISE = Hardware::SidConstants::kCtrlNoise;

enum class SIDFeatureFlags : std::uint32_t {
    None = 0,
    PWMSweep = 1U << 0U,
    Vibrato = 1U << 1U,
    BassFilter = 1U << 2U,
    VelocityFilter = 1U << 3U,
    FilterHP = 1U << 4U,
    FilterBP = 1U << 5U,
    HardSync = 1U << 6U,
    RingMod = 1U << 7U,
    KickSlide = 1U << 8U,
    PCMSample = 1U << 9U,
    SnareMacro = 1U << 10U,
    FilterPluck = 1U << 11U,
    FilterBrass = 1U << 12U,
    LeadFilter = 1U << 13U,
    PadFilter = 1U << 14U,
    FilterLFO = 1U << 15U,
    TestReset = 1U << 16U
};

struct SIDFeatureEntry {
    SIDFeatureFlags flag;
    std::string_view name;
};

inline constexpr std::array<SIDFeatureEntry, 17> kSidFeatureEntries = {{
    {SIDFeatureFlags::PWMSweep, "pwm_sweep"},
    {SIDFeatureFlags::Vibrato, "vibrato"},
    {SIDFeatureFlags::BassFilter, "bass_filter"},
    {SIDFeatureFlags::VelocityFilter, "velocity_filter"},
    {SIDFeatureFlags::FilterHP, "filter_hp"},
    {SIDFeatureFlags::FilterBP, "filter_bp"},
    {SIDFeatureFlags::HardSync, "hard_sync"},
    {SIDFeatureFlags::RingMod, "ring_mod"},
    {SIDFeatureFlags::KickSlide, "kick_slide"},
    {SIDFeatureFlags::PCMSample, "pcm_sample"},
    {SIDFeatureFlags::SnareMacro, "snare_macro"},
    {SIDFeatureFlags::FilterPluck, "filter_pluck"},
    {SIDFeatureFlags::FilterBrass, "filter_brass"},
    {SIDFeatureFlags::LeadFilter, "lead_filter"},
    {SIDFeatureFlags::PadFilter, "pad_filter"},
    {SIDFeatureFlags::FilterLFO, "filter_lfo"},
    {SIDFeatureFlags::TestReset, "test_reset"},
}};

struct SIDPatchParams {
    std::string_view name = "Piano";
    std::uint8_t waveMask = SID_WAVE_PULSE;
    std::uint8_t attackDecay = 0x09;
    std::uint8_t sustainReleaseBase = 0x05;
    std::uint8_t effectiveSustainRelease = 0xC5;
    std::uint16_t pulseWidth = 0x0600;
    std::uint32_t features = 0;
    float maxDrumLengthSec = 0.15F;
    int drumPriorityRank = 0;
};

struct MelodicPresetInfo {
    int programStart = 0;
    int programEnd = 7;
    int representativeProgram = 0;
    std::string name;
    SIDPatchParams baseParams;
};

struct PercussionKitInfo {
    std::vector<int> notes;
    std::string name;
    std::string drumClass;
    SIDPatchParams baseParams;
};

struct WaveformOption {
    std::string label;
    std::uint8_t waveMask = 0;
};

struct DecodedPatchInfo {
    std::uint8_t attack = 0;
    std::uint8_t decay = 0;
    std::uint8_t sustain = 0;
    std::uint8_t release = 0;
    float pulseDutyPct = 0.0F;
};

class MIDISoundBank {
   public:
    static void EnsureLoaded();
    static bool ReloadFromJsonFile(const std::string& jsonPath);

    static SIDPatchParams GetInstrumentParams(int program, int channel, int note, int velocity,
                                              Hardware::SIDModel chip = Hardware::SIDModel::MOS8580,
                                              std::uint8_t customWaveOverride = 0);

    static const std::vector<MelodicPresetInfo>& GetMelodicPresets();
    static const std::vector<PercussionKitInfo>& GetPercussionKits();
    static const std::vector<WaveformOption>& GetWaveformOptions();

    static std::string GetProgramName(int program);
    static std::string GetPercussionNoteName(int note);
    static std::string FormatWaveformMask(std::uint8_t waveMask);
    static std::vector<std::string> FormatFeatureList(std::uint32_t features);
    [[nodiscard]] static DecodedPatchInfo DecodePatchInfo(const SIDPatchParams& patch) noexcept;
    [[nodiscard]] static std::string FormatPatchSummary(const SIDPatchParams& patch);
};

}  // namespace GUI::MIDI

