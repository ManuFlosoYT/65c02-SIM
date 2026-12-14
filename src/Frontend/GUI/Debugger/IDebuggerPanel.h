#pragma once

#include <string_view>

#include "Frontend/Control/UIModalState.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace GUI {

struct DebuggerContext;

struct TelemetryRequirements {
    bool busTelemetry = false;
    bool subroutineProfiler = false;
    bool logicAnalyzer = false;
};

class IDebuggerPanel {
public:
    virtual ~IDebuggerPanel() = default;

    [[nodiscard]] virtual Control::DebuggerMode Mode() const noexcept = 0;
    [[nodiscard]] virtual std::string_view Title() const noexcept = 0;
    [[nodiscard]] virtual TelemetryRequirements Telemetry() const noexcept { return {}; }
    virtual void OnBackendChanged(Backend::IEmulatorBackend* backend) {}
    virtual void Draw(DebuggerContext& ctx) = 0;
};

}  // namespace GUI
