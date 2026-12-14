#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Hardware/Video/LCD.h"

namespace GUI {

void DrawLCDWindow(const Hardware::LCD::LCDSnapshot& snapshot, float uiScale, const WindowSlot& slot);

}  // namespace GUI
