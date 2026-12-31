#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Frontend/GUI/SIDAudioAnalyzer.h"

namespace Hardware {
class SID;
struct SIDTrackerFrame;
}  // namespace Hardware

namespace GUI {

class SIDFilterTrackerTab {
public:
    void Draw(Hardware::SID& sid, float uiScale);

private:
    bool autoScroll_ = true;
    size_t lastFrameCount_ = 0;
    std::vector<Hardware::SIDTrackerFrame> frames_;

    bool filterCacheValid_ = false;
    uint16_t cachedFc_ = 0;
    uint8_t cachedRes_ = 0;
    Hardware::SIDModel cachedModel_{};
    bool cachedLP_ = false;
    bool cachedBP_ = false;
    bool cachedHP_ = false;
    SIDAudioAnalyzer::FilterResponse cachedFilterResp_{};
};

}  // namespace GUI
