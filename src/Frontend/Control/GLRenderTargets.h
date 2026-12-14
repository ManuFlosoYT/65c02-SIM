#pragma once

#include <array>
#include <cstdint>

namespace Control {

enum class LayoutModeOverride : std::uint8_t { Auto = 0, ForceDesktop = 1, ForceTabbed = 2 };
enum class CompactTab : std::uint8_t { Console = 0, VRAM = 1, Control = 2, LCD = 3, SID = 4 };

struct RenderState {
    std::array<float, 2> sidWindowPos = {0.0F, 0.0F};
    std::array<float, 2> sidWindowSize = {0.0F, 0.0F};
    float uiScale = 1.0F;
    float crtTime = 0.0F;
    bool vramNeedsRefresh = false;
    bool crtNeedsReset = false;
    LayoutModeOverride layoutOverride = LayoutModeOverride::Auto;
    CompactTab activeMobileTab = CompactTab::Console;
};

}  // namespace Control
