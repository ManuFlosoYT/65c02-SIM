#pragma once

#include <array>
#include <memory>

#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct AppState;
class SessionController;
class SettingsController;
}  // namespace Control

namespace GUI {

struct DebuggerContext;

class DebuggerHost {
public:
    DebuggerHost();
    ~DebuggerHost();

    DebuggerHost(const DebuggerHost&) = delete;
    DebuggerHost& operator=(const DebuggerHost&) = delete;
    DebuggerHost(DebuggerHost&&) noexcept;
    DebuggerHost& operator=(DebuggerHost&&) noexcept;

    void Draw(Control::AppState& state,
              Control::SessionController& session,
              Control::SettingsController& settings);

private:
    [[nodiscard]] IDebuggerPanel* FindPanel(Control::DebuggerMode mode) const noexcept;
    void SyncBackendAndTelemetry(Control::AppState& state, const TelemetryRequirements& desired);
    void DrawSidebar(DebuggerContext& ctx, float sidebarWidth);
    void DrawModeButtons(Control::AppState& state, float sidebarWidth);
    void DrawControlButtons(DebuggerContext& ctx, float sidebarWidth);

    std::array<std::unique_ptr<IDebuggerPanel>, 10> panels_;
    Backend::IEmulatorBackend* lastBackend_ = nullptr;
    TelemetryRequirements activeTelemetry_{};
};

}  // namespace GUI
