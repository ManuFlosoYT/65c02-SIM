#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Control {
struct AppState;
}  // namespace Control

namespace Frontend {

void DrawGUIWindows(Control::AppState& state,
                    GUI::WorkspacePanels& panels,
                    const GUI::ILayoutStrategy& layout,
                    const GUI::LayoutMetrics& metrics,
                    unsigned int windowFlags);

}  // namespace Frontend
