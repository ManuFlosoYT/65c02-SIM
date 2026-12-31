#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <imgui.h>

#include "Frontend/GUI/Debugger/FlameGraphView.h"
#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Frontend/GUI/Debugger/SubroutineAggregator.h"
#include "Frontend/GUI/Video/DebugTexture2D.h"
#include "Hardware/Core/SubroutineProfiler.h"

namespace GUI {

class ProfilerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Profiler; }
    [[nodiscard]] const char* Title() const noexcept override { return "Profiler"; }
    [[nodiscard]] TelemetryRequirements Telemetry() const noexcept override {
        return {.subroutineProfiler = true};
    }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    void DrawSymbolLoader(DebuggerContext& ctx);
    const Hardware::SubroutineProfiler::Snapshot& GetCachedSnapshot(Backend::IEmulatorBackend& backend);
    void InvalidateSnapshotCache() noexcept;
    void DrawSubroutinesTab(const Hardware::SubroutineProfiler::Snapshot& snapshot, float uiScale);
    void DrawPageCrossAlertsTab(Backend::IEmulatorBackend& backend,
                                const Hardware::SubroutineProfiler::Snapshot& snapshot,
                                float uiScale);
    void DrawHeatmapTab(Backend::IEmulatorBackend& backend);

    FlameGraphView flameGraph_;
    DebugTexture2D heatmapTexture_;
    std::vector<uint32_t> heatmapPixels_;
    bool heatmapDirty_ = true;
    uint64_t lastProfilerCycles_ = 0;
    double lastHeatmapUpdateTime_ = -1.0;

    Hardware::SubroutineProfiler::Snapshot cachedSnapshot_;
    const Backend::IEmulatorBackend* cachedSnapshotBackend_ = nullptr;
    uint64_t cachedSnapshotVersion_ = UINT64_MAX;
    double lastSnapshotUpdateTime_ = -1.0;

    Backend::IEmulatorBackend* lastSyncedBackend_ = nullptr;
    std::size_t lastSyncedSymbolCount_ = 0;

    std::shared_ptr<const Hardware::FlameGraphNode> cachedSubRoot_;
    uint64_t cachedSubCycles_ = UINT64_MAX;
    std::string cachedSubFilter_;
    int cachedSubSortCol_ = -1;
    ImGuiSortDirection cachedSubSortDir_ = ImGuiSortDirection_None;
    std::vector<SubroutineMetric> cachedSubRows_;

    size_t cachedAlertCount_ = 0;
    uint64_t cachedAlertPenaltySum_ = 0;
    int cachedAlertSortCol_ = -1;
    ImGuiSortDirection cachedAlertSortDir_ = ImGuiSortDirection_None;
    bool alertsDirty_ = true;
    std::vector<Hardware::PageCrossAlert> cachedAlerts_;
};

}  // namespace GUI
