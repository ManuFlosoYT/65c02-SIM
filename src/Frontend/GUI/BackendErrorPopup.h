#pragma once

namespace Backend {
struct BackendErrorState;
}  // namespace Backend

namespace Control {
class BackendLifecycleController;
}  // namespace Control

namespace GUI {

void DrawBackendErrorPopup(Backend::BackendErrorState& errorState,
                           Control::BackendLifecycleController& lifecycle,
                           int cachedSidSampleRate,
                           float uiScale,
                           bool& requestExit);

}  // namespace GUI
