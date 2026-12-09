#pragma once

#include <imgui.h>

#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace GUI {

using namespace Control;

void DrawControlWindow(Control::AppState& state, const GUI::WindowSlot& slot);

}  // namespace GUI
