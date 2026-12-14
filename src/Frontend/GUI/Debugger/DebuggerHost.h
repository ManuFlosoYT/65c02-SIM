#pragma once

#include <memory>
#include <vector>

#include "Frontend/Control/UIModalState.h"
#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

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

    void Draw(DebuggerContext& ctx);
    void ResetAll();
    void NotifyBackendChanged(Backend::IEmulatorBackend* backend);

private:
    [[nodiscard]] IDebuggerPanel* FindPanel(Control::DebuggerMode mode) const noexcept;
    void SyncBackendAndTelemetry(Backend::IEmulatorBackend* current, const TelemetryRequirements& desired);
    void DrawSidebar(DebuggerContext& ctx, float sidebarWidth);
    void DrawModeButtons(DebuggerContext& ctx, float sidebarWidth);
    void DrawControlButtons(DebuggerContext& ctx, float sidebarWidth);

    std::vector<std::unique_ptr<IDebuggerPanel>> panels_;
    Backend::IEmulatorBackend* lastBackend_ = nullptr;
    TelemetryRequirements activeTelemetry_{};
};

}  // namespace GUI
