#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Hardware/Video/LCD.h"

namespace GUI {

void DrawLCDWindow(const Hardware::LCD::LCDSnapshot& snapshot, float uiScale, const WindowSlot& slot);

class LCDPanel {
public:
    void Draw(const Hardware::LCD::LCDSnapshot& snapshot, float uiScale, const WindowSlot& slot) const {
        DrawLCDWindow(snapshot, uiScale, slot);
    }
};

}  // namespace GUI
