#pragma once

#include <imgui.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "Frontend/GUI/SIDAudioAnalyzer.h"

namespace Hardware {
class SID;
}  // namespace Hardware

namespace GUI {

inline constexpr std::array<ImU32, 3> kSidVoiceColors = {
    IM_COL32(79, 195, 247, 240),
    IM_COL32(255, 183, 77, 240),
    IM_COL32(240, 98, 146, 240),
};

struct SIDFilterState {
    uint16_t fc = 0;
    uint8_t resonance = 0;
    bool route1 = false;
    bool route2 = false;
    bool route3 = false;
    bool mode3Off = false;
    bool modeHP = false;
    bool modeBP = false;
    bool modeLP = false;
    uint8_t volume = 0;
};

struct SpectrumBarStyle {
    float barHeight = 14.0F;
    float verticalPad = 1.0F;
    float minBarHeight = 1.5F;
    float minPeakHeight = 1.0F;
    float peakLineThickness = 1.0F;
    int peakLineAlpha = 200;
    bool drawBorder = false;
    float dummyExtraHeight = 0.0F;
};

[[nodiscard]] SIDFilterState DecodeSIDFilterState(uint8_t reg15, uint8_t reg16, uint8_t reg17, uint8_t reg18) noexcept;
[[nodiscard]] SIDFilterState DecodeSIDFilterState(const Hardware::SID& sid);
[[nodiscard]] std::string GetSIDWaveformText(uint8_t control);
[[nodiscard]] std::string FormatMidiNoteName(int midiNote, bool padNaturalWithDash = false);

void DrawSIDColoredText(const ImVec4& color, std::string_view text);
bool DrawSIDStatusPill(const char* label, bool active, bool interactive = true, float padX = 6.0F);
void DrawSIDMuteSoloButtons(Hardware::SID& sid, int voiceIndex);
void DrawSIDSpectrumBars(const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                         const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakHold,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakTimers,
                         const SpectrumBarStyle& style);

}  // namespace GUI
