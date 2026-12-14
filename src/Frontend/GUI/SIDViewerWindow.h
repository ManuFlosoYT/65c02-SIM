#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Frontend/GUI/SIDAudioAnalyzer.h"

namespace Control {
struct AppState;
}  // namespace Control

namespace Hardware {
class SID;
}  // namespace Hardware

namespace GUI {

class SIDViewerPanel {
public:
    void Draw(Control::AppState& state, bool midiAudioActive, const WindowSlot& slot);

private:
    static constexpr int kWaterfallCols = 32;
    static constexpr int kWaterfallRows = 28;

    struct WaterfallCell {
        float val = 0.0F;
        std::array<float, 3> voiceShares{1.0F / 3.0F, 1.0F / 3.0F, 1.0F / 3.0F};
    };

    void DrawContent(Control::AppState& state, bool shouldUpdate);
    void DrawVoiceWaveform(Hardware::SID& sid, int voiceIndex, bool shouldUpdate, bool phaseTrigger);
    void DrawVoiceParameters(const Hardware::SID& sid, int voiceIndex, bool showADSRWarning);
    void DrawVoiceADSRWarning(const Hardware::SID& sid, int voiceIndex, bool enabled);
    void DrawFullSpectrogramTab(Hardware::SID& sid,
                                const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                                const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                                bool shouldUpdate);
    void DrawFilterAndRegistersTab(Hardware::SID& sid);

    SIDAudioAnalyzer audioAnalyzer_;
    std::array<float, SIDAudioAnalyzer::NUM_BANDS> compactPeakHold_{};
    std::array<float, SIDAudioAnalyzer::NUM_BANDS> compactPeakTimers_{};
    std::array<float, SIDAudioAnalyzer::NUM_BANDS> fullPeakHold_{};
    std::array<float, SIDAudioAnalyzer::NUM_BANDS> fullPeakTimers_{};
    std::array<std::array<WaterfallCell, kWaterfallCols>, kWaterfallRows> waterfallGrid_{};
    std::array<uint64_t, 3> lastBugClock_{};
    std::array<double, 3> bugAlertTime_{-10.0, -10.0, -10.0};
    double sidTime_ = 0.0;
    bool autoScroll_ = true;
    size_t lastFrameCount_ = 0;
};

}  // namespace GUI
