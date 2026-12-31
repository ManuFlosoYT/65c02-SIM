#pragma once

#include <array>
#include <cstdint>

#include "Frontend/GUI/SIDAudioAnalyzer.h"

namespace Hardware {
class SID;
}  // namespace Hardware

namespace GUI {

class SIDOscilloscopeTab {
public:
    void Draw(Hardware::SID& sid,
              SIDAudioAnalyzer& analyzer,
              double sidTime,
              bool shouldUpdate,
              bool phaseTrigger,
              bool showADSRWarning,
              const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
              const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
              float uiScale);

private:
    void DrawVoiceWaveform(Hardware::SID& sid,
                           SIDAudioAnalyzer& analyzer,
                           int voiceIndex,
                           double sidTime,
                           bool shouldUpdate,
                           bool phaseTrigger,
                           float uiScale);
    void DrawVoiceADSRWarning(const Hardware::SID& sid, int voiceIndex, bool enabled, float uiScale);
    void DrawVoiceParameters(const Hardware::SID& sid, int voiceIndex, bool showADSRWarning, float uiScale);

    std::array<float, SIDAudioAnalyzer::NUM_BANDS> compactPeakHold_{};
    std::array<float, SIDAudioAnalyzer::NUM_BANDS> compactPeakTimers_{};
    std::array<uint64_t, 3> lastBugClock_{};
    std::array<double, 3> bugAlertTime_{-10.0, -10.0, -10.0};
};

}  // namespace GUI
