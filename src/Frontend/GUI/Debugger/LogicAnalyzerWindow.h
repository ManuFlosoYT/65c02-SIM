#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Frontend/GUI/Debugger/ICPinoutViewer.h"
#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Core/LogicAnalyzer.h"

struct ImDrawList;

namespace GUI {

enum class AnalyzerViewMode : std::uint8_t {
    Waveforms = 0,
    ICPinout = 1,
    SplitView = 2
};

enum class DraggedCursor : std::uint8_t {
    None = 0,
    CursorA = 1,
    CursorB = 2
};

class LogicAnalyzerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::LogicAnalyzer; }
    [[nodiscard]] const char* Title() const noexcept override { return "Logic Analyzer"; }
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
    void DrawWaveforms(std::span<const Hardware::LogicSample> visibleSamples, float uiScale);
    void HandleWaveformHoverAndDrag(ImDrawList* drawList,
                                    std::span<const Hardware::LogicSample> visibleSamples,
                                    float originX,
                                    float rulerY,
                                    float bottomY,
                                    float canvasWidth,
                                    float pixelsPerCycle,
                                    float uiScale);
    void DrawWaveformCursors(ImDrawList* drawList,
                             int numVisible,
                             float originX,
                             float rulerY,
                             float bottomY,
                             float pixelsPerCycle,
                             float uiScale) const;

    AnalyzerViewMode viewMode_ = AnalyzerViewMode::SplitView;
    ICPinoutViewer pinoutViewer_;
    int visibleCycles_ = 128;
    int scrollOffset_ = 0;
    bool showPortBits_ = false;
    bool enableCursors_ = false;
    int cursorA_ = 32;
    int cursorB_ = 96;
    DraggedCursor draggingCursor_ = DraggedCursor::None;
    int hoveredCycleOffset_ = -1;
    uint64_t lastWriteIdx_ = UINT64_MAX;
    size_t lastCopied_ = 0;
    int lastScrollOffset_ = -1;
    int lastVisibleCycles_ = -1;
    std::vector<Hardware::LogicSample> sampleScratch_;
};

}  // namespace GUI
