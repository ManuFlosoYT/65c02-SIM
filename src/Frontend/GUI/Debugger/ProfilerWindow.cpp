#include "Frontend/GUI/Debugger/ProfilerWindow.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <span>
#include <string>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/SymbolLoaderService.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/MemoryHeatmapExporter.h"
#include "Frontend/GUI/Debugger/MemoryHeatmapRasterizer.h"
#include "Frontend/GUI/Debugger/SymbolPickerWidget.h"

namespace GUI {

namespace {

void DrawProfilerTooltip(std::span<const uint32_t> counts,
                         std::span<const uint32_t> readCounts,
                         std::span<const uint32_t> writeCounts,
                         float imgSizeX,
                         float imgSizeY) {
    const auto maybeAddr = ScreenPosToMemoryAddress(ImGui::GetMousePos(), ImGui::GetItemRectMin(), ImVec2(imgSizeX, imgSizeY));
    if (!maybeAddr) {
        return;
    }
    const uint16_t addr = *maybeAddr;

    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted("Memory Inspector");
        ImGui::Separator();

        ImGui::TextUnformatted(std::format("Address:  0x{:04X}", addr).c_str());
        ImGui::TextUnformatted(std::format("Accesses: {}", counts[addr]).c_str());
        ImGui::TextColored(ImVec4(0.3F, 0.6F, 1.0F, 1.0F), "%s", std::format("Reads:    {}", readCounts[addr]).c_str());
        ImGui::TextColored(ImVec4(1.0F, 0.3F, 0.3F, 1.0F), "%s", std::format("Writes:   {}", writeCounts[addr]).c_str());

        ImGui::EndTooltip();
    }
}

}  // namespace

void ProfilerPanel::InvalidateSnapshotCache() noexcept {
    cachedSnapshotVersion_ = UINT64_MAX;
    lastSnapshotUpdateTime_ = -1.0;
}

const Hardware::SubroutineProfiler::Snapshot& ProfilerPanel::GetCachedSnapshot(Backend::IEmulatorBackend& backend) {
    const auto& profiler = backend.GetSubroutineProfiler();
    const uint64_t currentVersion = profiler.GetVersion();
    const bool backendChanged = (cachedSnapshotBackend_ != &backend);
    const bool versionChanged = (currentVersion != cachedSnapshotVersion_);
    const bool isRunning = !backend.IsPaused() && !backend.IsHalted();
    const double now = ImGui::GetTime();
    constexpr double kRefreshIntervalSec = 1.0 / 15.0;
    const bool dueForRefresh = backendChanged || !isRunning || lastSnapshotUpdateTime_ < 0.0 ||
                               (now - lastSnapshotUpdateTime_) >= kRefreshIntervalSec;
    if (backendChanged || (versionChanged && dueForRefresh)) {
        cachedSnapshot_ = profiler.GetSnapshot();
        cachedSnapshotBackend_ = &backend;
        cachedSnapshotVersion_ = currentVersion;
        lastSnapshotUpdateTime_ = now;
    }
    return cachedSnapshot_;
}

void ProfilerPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    std::vector<uint32_t>().swap(heatmapPixels_);
    heatmapDirty_ = true;
    lastProfilerCycles_ = 0;
    lastHeatmapUpdateTime_ = -1.0;
    cachedSnapshot_ = {};
    cachedSnapshotBackend_ = nullptr;
    InvalidateSnapshotCache();
    lastSyncedBackend_ = nullptr;
    flameGraph_.ResetZoom();
    cachedSubRoot_.reset();
    cachedSubCycles_ = UINT64_MAX;
    cachedSubRows_.clear();
    cachedAlertCount_ = 0;
    cachedAlertPenaltySum_ = 0;
    alertsDirty_ = true;
    cachedAlerts_.clear();
}

void ProfilerPanel::Reset() {
    OnBackendChanged(nullptr);
    flameGraph_.ClearFilter();
    lastSyncedSymbolCount_ = 0;
    cachedSubFilter_.clear();
}

void ProfilerPanel::DrawSymbolLoader(DebuggerContext& ctx) {
    SymbolPickerWidget::DrawLoadButton("ProfilerLoadDbgKey", ctx.rom, ctx.backend);
    ImGui::SameLine();
    if (ctx.rom.symbols.IsLoaded()) {
        const std::string loadedText = std::format("Symbols: {} loaded", ctx.rom.symbols.GetSymbolCount());
        ImGui::TextColored(ImVec4(0.4F, 0.85F, 0.4F, 1.0F), "%s", loadedText.c_str());
    } else {
        ImGui::TextColored(ImVec4(0.7F, 0.7F, 0.7F, 1.0F), "No symbols loaded");
    }
}

void ProfilerPanel::DrawSubroutinesTab(const Hardware::SubroutineProfiler::Snapshot& snapshot, float uiScale) {
    if (!snapshot.root || snapshot.root->children.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.7F, 0.7F, 0.7F, 1.0F), "No subroutine profiling data recorded yet.");
        return;
    }

    const bool filterChanged = flameGraph_.DrawFilterControls(
        "##SubFilter", "Filter subroutines...", 200.0F * uiScale, "Clear Filter");

    const std::string_view currentFilter = flameGraph_.FilterText();
    const bool snapshotChanged = (snapshot.root != cachedSubRoot_ || snapshot.totalCycles != cachedSubCycles_);
    bool needsResort = false;

    if (snapshotChanged || filterChanged || currentFilter != cachedSubFilter_) {
        cachedSubRows_ = SubroutineAggregator::Aggregate(snapshot.root, currentFilter);
        cachedSubRoot_ = snapshot.root;
        cachedSubCycles_ = snapshot.totalCycles;
        cachedSubFilter_ = std::string(currentFilter);
        needsResort = true;
    }

    ImGui::SameLine();
    ImGui::Text("Total Subroutines: %zu", cachedSubRows_.size());

    if (ImGui::BeginTable("SubroutineTable", 6,
                          ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 65.0F);
        ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_WidthFixed, 75.0F);
        ImGui::TableSetupColumn("Total Cycles (incl.)", ImGuiTableColumnFlags_WidthFixed, 150.0F);
        ImGui::TableSetupColumn("Self Cycles (excl.)", ImGuiTableColumnFlags_WidthFixed, 150.0F);
        ImGui::TableSetupColumn("Page Cross Alerts", ImGuiTableColumnFlags_WidthFixed, 110.0F);
        ImGui::TableHeadersRow();

        ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs();
        if (sortSpecs != nullptr && sortSpecs->SpecsCount > 0) {
            const auto& spec = sortSpecs->Specs[0];
            if (needsResort || sortSpecs->SpecsDirty || spec.ColumnIndex != cachedSubSortCol_ ||
                spec.SortDirection != cachedSubSortDir_) {
                cachedSubSortCol_ = spec.ColumnIndex;
                cachedSubSortDir_ = spec.SortDirection;
                sortSpecs->SpecsDirty = false;
                const bool asc = (spec.SortDirection == ImGuiSortDirection_Ascending);
                std::sort(cachedSubRows_.begin(), cachedSubRows_.end(),
                          [col = spec.ColumnIndex, asc](const SubroutineMetric& a, const SubroutineMetric& b) {
                              switch (col) {
                                  case 0: return asc ? a.name < b.name : a.name > b.name;
                                  case 1: return asc ? a.address < b.address : a.address > b.address;
                                  case 2: return asc ? a.callCount < b.callCount : a.callCount > b.callCount;
                                  case 3: return asc ? a.totalCycles < b.totalCycles : a.totalCycles > b.totalCycles;
                                  case 4: return asc ? a.selfCycles < b.selfCycles : a.selfCycles > b.selfCycles;
                                  case 5:
                                      return asc ? a.pageCrossPenalties < b.pageCrossPenalties
                                                 : a.pageCrossPenalties > b.pageCrossPenalties;
                                  default: return false;
                              }
                          });
            }
        }

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(cachedSubRows_.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const auto& row = cachedSubRows_[static_cast<size_t>(i)];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (row.isInterrupt) {
                    ImGui::TextColored(ImVec4(1.0F, 0.4F, 0.4F, 1.0F), "[INT] %s", row.name.c_str());
                } else {
                    ImGui::TextUnformatted(row.name.c_str());
                }

                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(FormatHex16(row.address).c_str());

                ImGui::TableSetColumnIndex(2);
                ImGui::Text("%u", row.callCount);

                ImGui::TableSetColumnIndex(3);
                const double totPct =
                    snapshot.totalCycles > 0 ? (100.0 * static_cast<double>(row.totalCycles) / static_cast<double>(snapshot.totalCycles)) : 0.0;
                ImGui::Text("%llu (%.1f%%)", static_cast<unsigned long long>(row.totalCycles), totPct);

                ImGui::TableSetColumnIndex(4);
                const double selfPct =
                    snapshot.totalCycles > 0 ? (100.0 * static_cast<double>(row.selfCycles) / static_cast<double>(snapshot.totalCycles)) : 0.0;
                ImGui::Text("%llu (%.1f%%)", static_cast<unsigned long long>(row.selfCycles), selfPct);

                ImGui::TableSetColumnIndex(5);
                if (row.pageCrossPenalties > 0) {
                    ImGui::TextColored(ImVec4(1.0F, 0.85F, 0.2F, 1.0F), "⚠️ %u (+%u)", row.pageCrossPenalties,
                                       row.pageCrossPenalties);
                } else {
                    ImGui::TextDisabled("-");
                }
            }
        }

        ImGui::EndTable();
    }
}

void ProfilerPanel::DrawPageCrossAlertsTab(Backend::IEmulatorBackend& backend,
                                           const Hardware::SubroutineProfiler::Snapshot& snapshot) {
    if (snapshot.pageCrossAlerts.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.4F, 0.8F, 0.4F, 1.0F), "✓ No page boundary crossings detected.");
        ImGui::Spacing();
        ImGui::TextWrapped(
            "Indexed addressing modes (e.g. LDA $10FF,X or LDA ($80),Y) take 1 extra CPU cycle whenever an indexed "
            "address calculation crosses a 256-byte page boundary. When page crossings occur during execution, they "
            "are reported here with actionable buffer alignment advice.");
        return;
    }

    uint64_t totalPenalties = 0;
    for (const auto& alert : snapshot.pageCrossAlerts) {
        totalPenalties += alert.count;
    }

    ImGui::Text("Total page cross penalties: %llu extra CPU cycles consumed",
                static_cast<unsigned long long>(totalPenalties));
    ImGui::SameLine();
    if (ImGui::Button("Clear Alerts")) {
        backend.GetSubroutineProfiler().Clear();
        alertsDirty_ = true;
        InvalidateSnapshotCache();
    }

    bool needsResort = false;
    if (alertsDirty_ || snapshot.pageCrossAlerts.size() != cachedAlertCount_ ||
        totalPenalties != cachedAlertPenaltySum_) {
        cachedAlerts_ = snapshot.pageCrossAlerts;
        cachedAlertCount_ = snapshot.pageCrossAlerts.size();
        cachedAlertPenaltySum_ = totalPenalties;
        alertsDirty_ = false;
        needsResort = true;
    }

    if (ImGui::BeginTable("PageCrossTable", 5,
                          ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn("Instruction PC",
                                ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_WidthFixed, 100.0F);
        ImGui::TableSetupColumn("Subroutine", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Base -> Effective Addr", ImGuiTableColumnFlags_WidthFixed, 180.0F);
        ImGui::TableSetupColumn("Penalties", ImGuiTableColumnFlags_WidthFixed, 100.0F);
        ImGui::TableSetupColumn("Optimization Advice", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs();
        if (sortSpecs != nullptr && sortSpecs->SpecsCount > 0) {
            const auto& spec = sortSpecs->Specs[0];
            if (needsResort || sortSpecs->SpecsDirty || spec.ColumnIndex != cachedAlertSortCol_ ||
                spec.SortDirection != cachedAlertSortDir_) {
                cachedAlertSortCol_ = spec.ColumnIndex;
                cachedAlertSortDir_ = spec.SortDirection;
                sortSpecs->SpecsDirty = false;
                const bool asc = (spec.SortDirection == ImGuiSortDirection_Ascending);
                std::sort(cachedAlerts_.begin(), cachedAlerts_.end(),
                          [col = spec.ColumnIndex, asc](const Hardware::PageCrossAlert& a,
                                                        const Hardware::PageCrossAlert& b) {
                              switch (col) {
                                  case 0: return asc ? a.pc < b.pc : a.pc > b.pc;
                                  case 1: return asc ? a.subroutineName < b.subroutineName : a.subroutineName > b.subroutineName;
                                  case 2: return asc ? a.baseAddr < b.baseAddr : a.baseAddr > b.baseAddr;
                                  case 3: return asc ? a.count < b.count : a.count > b.count;
                                  default: return false;
                              }
                          });
            }
        }

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(cachedAlerts_.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const auto& alert = cachedAlerts_[static_cast<size_t>(i)];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(FormatHex16(alert.pc).c_str());

                ImGui::TableSetColumnIndex(1);
                const std::string subLabel =
                    alert.subroutineName.empty()
                        ? FormatHex16(alert.subroutineAddr)
                        : std::format("{} ({})", alert.subroutineName, FormatHex16(alert.subroutineAddr));
                ImGui::TextUnformatted(subLabel.c_str());

                ImGui::TableSetColumnIndex(2);
                const std::string addrRange =
                    std::format("{} -> {}", FormatHex16(alert.baseAddr), FormatHex16(alert.effectiveAddr));
                ImGui::TextUnformatted(addrRange.c_str());

                ImGui::TableSetColumnIndex(3);
                ImGui::TextColored(ImVec4(1.0F, 0.85F, 0.2F, 1.0F), "%u (+%u cyc)", alert.count, alert.count);

                ImGui::TableSetColumnIndex(4);
                const std::string advice = std::format(
                    "Align buffer at {} to 256 bytes (.align 256) to eliminate penalty",
                    FormatHex16(alert.baseAddr));
                ImGui::TextUnformatted(advice.c_str());
            }
        }

        ImGui::EndTable();
    }
}

void ProfilerPanel::DrawHeatmapTab(Backend::IEmulatorBackend& backend) {
    const std::span<const uint32_t> counts(backend.GetProfilerCounts(), DebugTexture2D::kPixelCount);
    const std::span<const uint32_t> readCounts(backend.GetProfilerReadCounts(), DebugTexture2D::kPixelCount);
    const std::span<const uint32_t> writeCounts(backend.GetProfilerWriteCounts(), DebugTexture2D::kPixelCount);

    const uint64_t currentCycles = backend.GetTotalCycles();
    const bool cyclesChanged = (currentCycles != lastProfilerCycles_);
    const bool isRunning = !backend.IsPaused() && !backend.IsHalted();
    const double now = ImGui::GetTime();
    constexpr double kHeatmapIntervalSec = 1.0 / 15.0;
    const bool dueForUpload = heatmapDirty_ || lastHeatmapUpdateTime_ < 0.0 ||
                              (!isRunning && cyclesChanged) ||
                              (isRunning && (now - lastHeatmapUpdateTime_) >= kHeatmapIntervalSec);
    if (dueForUpload) {
        if (heatmapPixels_.size() != DebugTexture2D::kPixelCount) {
            heatmapPixels_.resize(DebugTexture2D::kPixelCount);
        }
        const std::span<uint32_t, DebugTexture2D::kPixelCount> pixelSpan(
            heatmapPixels_.data(), DebugTexture2D::kPixelCount);
        MemoryHeatmapRasterizer::BuildHeatmapPixels(readCounts, writeCounts, pixelSpan);
        heatmapTexture_.Upload(pixelSpan);
        lastProfilerCycles_ = currentCycles;
        lastHeatmapUpdateTime_ = now;
        heatmapDirty_ = false;
    }

    if (ImGui::Button("Clear Data")) {
        backend.ClearProfiler();
        backend.GetSubroutineProfiler().Clear();
        heatmapDirty_ = true;
        InvalidateSnapshotCache();
    }
    ImGui::SameLine();
    if (ImGui::Button("Export RAW")) {
        MemoryHeatmapExporter::ExportRaw(readCounts, writeCounts);
    }
    ImGui::SameLine();
    if (ImGui::Button("Export as BMP") && heatmapPixels_.size() == DebugTexture2D::kPixelCount) {
        MemoryHeatmapExporter::ExportBmp(
            std::span<const uint32_t, DebugTexture2D::kPixelCount>(
                heatmapPixels_.data(), DebugTexture2D::kPixelCount));
    }
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(1.0F, 0.3F, 0.3F, 1.0F), "Write (Red)");
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.3F, 0.6F, 1.0F, 1.0F), "Read (Blue)");

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float size = std::min(avail.x, avail.y) * 0.9F;
    if (size > 10.0F) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail.x - size) * 0.5F);
        ImGui::Image(heatmapTexture_.ImGuiTextureId(), ImVec2(size, size));

        if (ImGui::IsItemHovered()) {
            DrawProfilerTooltip(counts, readCounts, writeCounts, size, size);
        }
    }
}

void ProfilerPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }
    const std::size_t symbolCount = ctx.rom.symbols.GetSymbolCount();
    if (ctx.backend != lastSyncedBackend_ || symbolCount != lastSyncedSymbolCount_) {
        Control::SymbolLoaderService::SyncToBackend(ctx.rom, ctx.backend);
        lastSyncedBackend_ = ctx.backend;
        lastSyncedSymbolCount_ = symbolCount;
    }

    DrawSymbolLoader(ctx);
    ImGui::Spacing();

    if (ImGui::BeginTabBar("ProfilerTabs", ImGuiTabBarFlags_None)) {
        if (ImGui::BeginTabItem("Flame Graph")) {
            auto& profiler = ctx.backend->GetSubroutineProfiler();
            const auto& snapshot = GetCachedSnapshot(*ctx.backend);
            const FlameGraphActions actions = flameGraph_.Draw(snapshot, profiler.IsEnabled(), ctx.uiScale);
            if (actions.clearData) {
                ctx.backend->ClearProfiler();
                profiler.Clear();
                heatmapDirty_ = true;
                InvalidateSnapshotCache();
            }
            if (actions.setCaptureEnabled.has_value()) {
                profiler.SetEnabled(*actions.setCaptureEnabled);
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Subroutines")) {
            const auto& snapshot = GetCachedSnapshot(*ctx.backend);
            DrawSubroutinesTab(snapshot, ctx.uiScale);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Page Cross Alerts")) {
            const auto& snapshot = GetCachedSnapshot(*ctx.backend);
            DrawPageCrossAlertsTab(*ctx.backend, snapshot);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Memory Heatmap")) {
            DrawHeatmapTab(*ctx.backend);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

}  // namespace GUI
