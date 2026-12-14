#pragma once

#include <span>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Core/LogicAnalyzer.h"

namespace GUI {

class LogicAnalyzerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::LogicAnalyzer; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Logic Analyzer"; }
    [[nodiscard]] TelemetryRequirements Telemetry() const noexcept override {
        return {.logicAnalyzer = true};
    }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    [[nodiscard]] std::span<const Hardware::LogicSample> ComputeVisibleSamples(size_t copied) const noexcept;
    void DrawTopBar(DebuggerContext& ctx,
                    Hardware::LogicAnalyzer& analyzer,
                    std::span<const Hardware::LogicSample> visibleSamples);
    void DrawWaveforms(std::span<const Hardware::LogicSample> visibleSamples);

    int viewMode_ = 2;
    int selectedChip_ = 0;
    int visibleCycles_ = 128;
    int scrollOffset_ = 0;
    bool showPortBits_ = false;
    bool enableCursors_ = false;
    int cursorA_ = 32;
    int cursorB_ = 96;
    int draggingCursor_ = 0;
    int hoveredCycleOffset_ = -1;
    std::vector<Hardware::LogicSample> sampleScratch_;
};

}  // namespace GUI
