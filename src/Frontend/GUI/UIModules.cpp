#include "Frontend/GUI/UIModules.h"

#include <imgui.h>

#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/SDKUpdatePopup.h"
#include "Frontend/GUI/UpdatePopup.h"
#include "Frontend/Platform/PlatformCapabilities.h"

namespace Frontend {

void DrawGUIWindows(Control::AppState& state,
                    GUI::WorkspacePanels& panels,
                    const GUI::ILayoutStrategy& layout,
                    const GUI::LayoutMetrics& metrics,
                    unsigned int windowFlags) {
    GUI::DrawUpdatePopup(state);
    if (Frontend::Platform::SupportsSDKUpdates()) {
        GUI::DrawSDKUpdatePopup(state);
    }
    layout.DrawWorkspace(state, panels, metrics, static_cast<ImGuiWindowFlags>(windowFlags));
}

}  // namespace Frontend
