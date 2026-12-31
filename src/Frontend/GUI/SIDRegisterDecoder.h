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

bool DrawSIDStatusPill(const char* label, bool active, bool interactive = true, float padX = 6.0F, float uiScale = 1.0F);
void DrawSIDMuteSoloButtons(Hardware::SID& sid, int voiceIndex, float uiScale = 1.0F);
void DrawSIDSpectrumBars(const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                         const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakHold,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakTimers,
                         const SpectrumBarStyle& style,
                         float uiScale = 1.0F);

}  // namespace GUI
