#include "Frontend/GUI/UIModules.h"
#include <imgui.h>
#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/SIDViewerWindow.h"
#include "Frontend/GUI/UpdatePopup.h"
#include "Frontend/GUI/SDKUpdatePopup.h"
#include "Frontend/GUI/MIDI/MIDIWorkspaceWindow.h"

namespace Frontend {

void DrawGUIWindows(Control::AppState& state, const GUI::ILayoutStrategy& layout, const GUI::LayoutMetrics& metrics, unsigned int windowFlags) {
    GUI::DrawUpdatePopup(state);
#ifndef TARGET_WASM
    GUI::DrawSDKUpdatePopup(state);
#endif
    if (state.ide.open && state.ide.mode == Control::IDEMode::MIDI) {
        GUI::WindowSlot sidSlot{ImVec2(metrics.workPos.x + (metrics.workSize.x * 0.47F), metrics.workPos.y), ImVec2(metrics.workSize.x * 0.53F, metrics.topSectionHeight), static_cast<ImGuiWindowFlags>(windowFlags), false, false};
        GUI::DrawSIDViewerWindow(state, sidSlot);
        GUI::DrawMIDIWorkspaceWindow(state, metrics.workPos, metrics.workSize, metrics.topSectionHeight, static_cast<ImGuiWindowFlags>(windowFlags));
        return;
    }
    layout.DrawWorkspace(state, metrics, static_cast<ImGuiWindowFlags>(windowFlags));
}

}  // namespace Frontend
