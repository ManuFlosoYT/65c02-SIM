#pragma once

#include <cstdint>
#include <string_view>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace GUI {

class DebuggerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Debugger; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Debugger"; }
    [[nodiscard]] TelemetryRequirements Telemetry() const noexcept override {
        return {.busTelemetry = heatmapEnabled_};
    }
    void Draw(DebuggerContext& ctx) override;

private:
    void DrawCPURegisters(DebuggerContext& ctx);
    void DrawMemoryEditor(DebuggerContext& ctx);
    void DrawTools(DebuggerContext& ctx);

    uint16_t startAddr_ = 0x0000;
    uint16_t endAddr_ = 0x00FF;
    bool heatmapEnabled_ = true;
};

}  // namespace GUI
