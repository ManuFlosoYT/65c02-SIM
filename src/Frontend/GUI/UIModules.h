#pragma once

#include <imgui.h>
#include "Frontend/Control/AppState.h"
#include "Frontend/MediaExporter.h"
#include "Frontend/GUI/FileDialogs.h"
#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/RecordingManager.h"
#include <memory>

namespace Frontend {
    void DrawGUIWindows(Control::AppState& state, const GUI::ILayoutStrategy& layout, const GUI::LayoutMetrics& metrics, unsigned int windowFlags);
}
