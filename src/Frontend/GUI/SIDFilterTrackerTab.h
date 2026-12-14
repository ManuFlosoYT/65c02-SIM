#pragma once

#include <cstddef>

namespace Hardware {
class SID;
}  // namespace Hardware

namespace GUI {

class SIDFilterTrackerTab {
public:
    void Draw(Hardware::SID& sid);

private:
    bool autoScroll_ = true;
    size_t lastFrameCount_ = 0;
};

}  // namespace GUI
