#include "Frontend/GUI/UIModules.h"

#include <imgui.h>

namespace Frontend {

void DrawGUIWindows(GUI::WorkspaceContext& ctx,
                    GUI::WorkspacePanels& panels,
                    const GUI::ILayoutStrategy& layout,
                    const GUI::LayoutMetrics& metrics,
                    unsigned int windowFlags) {
    layout.DrawWorkspace(ctx, panels, metrics, static_cast<ImGuiWindowFlags>(windowFlags));
}

}  // namespace Frontend
