#pragma once

#include <array>

#include "Frontend/GUI/SIDAudioAnalyzer.h"

namespace Hardware {
class SID;
}  // namespace Hardware

namespace GUI {

class SIDSpectrumTab {
public:
    void Draw(Hardware::SID& sid,
              const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
              const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
              bool shouldUpdate,
              float uiScale);

private:
    static constexpr int kWaterfallCols = 32;
    static constexpr int kWaterfallRows = 28;

    struct WaterfallCell {
        float val = 0.0F;
        std::array<float, 3> voiceShares{1.0F / 3.0F, 1.0F / 3.0F, 1.0F / 3.0F};
    };

    std::array<float, SIDAudioAnalyzer::NUM_BANDS> fullPeakHold_{};
    std::array<float, SIDAudioAnalyzer::NUM_BANDS> fullPeakTimers_{};
    std::array<std::array<WaterfallCell, kWaterfallCols>, kWaterfallRows> waterfallGrid_{};
    int waterfallHead_ = 0;
};

}  // namespace GUI
