#include "Frontend/GUI/Debugger/FlameGraphView.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/SubroutineAggregator.h"

namespace GUI {

namespace {

using Hardware::FlameGraphNode;

std::shared_ptr<FlameGraphNode> FindNodeByPath(
    const std::shared_ptr<FlameGraphNode>& root,
    const std::vector<std::pair<uint16_t, bool>>& path) {
    if (!root) {
        return nullptr;
    }
    auto current = root;
    for (const auto& [addr, isInterrupt] : path) {
        std::shared_ptr<FlameGraphNode> next = nullptr;
        for (const auto& child : current->children) {
            if (child && child->address == addr && child->isInterrupt == isInterrupt) {
                next = child;
                break;
            }
        }
        if (!next) {
            return nullptr;
        }
        current = next;
    }
    return current;
}

bool MatchesLoweredFilter(std::string_view name, uint16_t addr, std::string_view loweredFilter) {
    std::string lowerName;
    lowerName.reserve(name.size());
    for (char c : name) {
        lowerName.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lowerName.find(loweredFilter) != std::string::npos) {
        return true;
    }
    std::array<char, 8> hexBuf{};
    const auto res = std::format_to_n(hexBuf.data(), hexBuf.size() - 1, "${:04x}", addr);
    const size_t len = std::min(static_cast<size_t>(res.size), hexBuf.size() - 1);
    hexBuf.at(len) = '\0';
    const std::string_view hexDollar(hexBuf.data(), len);
    return hexDollar.find(loweredFilter) != std::string::npos ||
           hexDollar.substr(1).find(loweredFilter) != std::string::npos;
}

}  // namespace

bool FlameGraphView::DrawFilterControls(const char* inputId,
                                        const char* hint,
                                        float width,
                                        const char* clearLabel) {
    ImGui::SetNextItemWidth(width);
    bool changed = ImGui::InputTextWithHint(inputId, hint, filter_.data(), filter_.size());
    if (filter_[0] != '\0') {
        ImGui::SameLine();
        if (ImGui::SmallButton(clearLabel)) {
            filter_[0] = '\0';
            changed = true;
        }
    }
    return changed;
}

FlameGraphActions FlameGraphView::Draw(const Hardware::SubroutineProfiler::Snapshot& snapshot,
                                       bool captureEnabled,
                                       float uiScale) {
    FlameGraphActions actions;
    if (ImGui::Button("Clear Data")) {
        actions.clearData = true;
        zoomPath_.clear();
    }
    ImGui::SameLine();
    bool enabled = captureEnabled;
    if (ImGui::Checkbox("Capture", &enabled)) {
        actions.setCaptureEnabled = enabled;
    }
    ImGui::SameLine();
    const bool hasZoom = !zoomPath_.empty();
    if (!hasZoom) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("Reset Zoom")) {
        zoomPath_.clear();
    }
    if (!hasZoom) {
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Root at Top", &rootAtTop_);
    ImGui::SameLine();
    DrawFilterControls("##ProfilerFilter", "Filter...", 160.0F * uiScale, "X");
    ImGui::SameLine();
    ImGui::Text("Total Cycles: %llu", static_cast<unsigned long long>(snapshot.totalCycles));

    if (snapshot.totalCycles == 0 || !snapshot.root || snapshot.root->children.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.7F, 0.7F, 0.7F, 1.0F),
                           "No profiler data recorded yet. Enable 'Capture' and run code in the emulator.");
        return actions;
    }

    auto activeRoot = FindNodeByPath(snapshot.root, zoomPath_);
    if (!activeRoot) {
        zoomPath_.clear();
        activeRoot = snapshot.root;
    }

    const uint64_t activeTotalCycles = activeRoot->totalCycles;
    if (activeTotalCycles == 0) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.7F, 0.7F, 0.7F, 1.0F), "Selected subtree has 0 total cycles.");
        return actions;
    }

    boxes_.clear();
    if (boxes_.capacity() < 64) {
        boxes_.reserve(64);
    }

    auto traverse = [&](auto& self, const std::shared_ptr<FlameGraphNode>& node, int depth,
                        int parentIdx, double startFrac, double widthFrac) -> void {
        if (!node || widthFrac <= 0.0 || depth > 128) {
            return;
        }
        const int myIdx = static_cast<int>(boxes_.size());
        boxes_.push_back({node, depth, parentIdx, startFrac, widthFrac});
        double runningFrac = startFrac;
        for (const auto& child : node->children) {
            if (!child || child->totalCycles == 0) {
                continue;
            }
            const double childWidthFrac = static_cast<double>(child->totalCycles) / static_cast<double>(activeTotalCycles);
            self(self, child, depth + 1, myIdx, runningFrac, childWidthFrac);
            runningFrac += childWidthFrac;
        }
    };

    traverse(traverse, activeRoot, 0, -1, 0.0, 1.0);

    int maxDepth = 0;
    for (const auto& box : boxes_) {
        maxDepth = std::max(maxDepth, box.depth);
    }

    const bool filterActive = HasFilter();
    std::string loweredFilter;
    if (filterActive) {
        const std::string_view rawFilter = FilterText();
        loweredFilter.reserve(rawFilter.size());
        for (char c : rawFilter) {
            loweredFilter.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
    }

    constexpr float kRowHeight = 24.0F;
    const float canvasHeight = static_cast<float>(maxDepth + 1) * kRowHeight;

    if (ImGui::BeginChild("FlameGraphCanvas", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar)) {
        const ImVec2 screenOrigin = ImGui::GetCursorScreenPos();
        const float contentWidth = std::max(ImGui::GetContentRegionAvail().x, 300.0F);
        const float scrollY = ImGui::GetScrollY();
        const float viewTopY = screenOrigin.y + scrollY;
        const float viewBotY = viewTopY + ImGui::GetWindowHeight();
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        ImGui::Dummy(ImVec2(contentWidth, canvasHeight));

        std::vector<std::pair<uint16_t, bool>> nextZoomPath = zoomPath_;
        bool zoomChanged = false;

        for (std::size_t i = 0; i < boxes_.size(); i++) {
            const auto& box = boxes_[i];
            const float boxY0 = rootAtTop_ ? (screenOrigin.y + static_cast<float>(box.depth) * kRowHeight)
                                           : (screenOrigin.y + static_cast<float>(maxDepth - box.depth) * kRowHeight);
            const float boxY1 = boxY0 + kRowHeight - 1.0F;
            if (boxY1 < viewTopY || boxY0 > viewBotY) {
                continue;
            }

            const float x0 = screenOrigin.x + static_cast<float>(box.startFraction * contentWidth);
            const float x1 = screenOrigin.x + static_cast<float>((box.startFraction + box.widthFraction) * contentWidth);
            if ((x1 - x0) < 0.5F) {
                continue;
            }

            const float boxX0 = x0;
            const float boxX1 = std::max(x0 + 1.0F, x1 - 1.0F);

            uint32_t hash = 2166136261U;
            for (char c : box.node->name) {
                hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
            }
            hash = (hash ^ box.node->address);

            const float h = 0.02F + 0.12F * (static_cast<float>(hash & 0xFF) / 255.0F);
            const float s = 0.70F + 0.25F * (static_cast<float>((hash >> 8) & 0xFF) / 255.0F);
            const float v = 0.80F + 0.15F * (static_cast<float>((hash >> 16) & 0xFF) / 255.0F);

            ImVec4 boxColor = ImColor::HSV(h, s, v);
            const bool hasPenalties = (box.node->pageCrossPenalties > 0);
            if (hasPenalties) {
                boxColor = ImVec4(std::min(boxColor.x * 1.3F, 1.0F), boxColor.y * 0.6F, boxColor.z * 0.6F, 1.0F);
            }

            bool matchesFilter = true;
            if (filterActive) {
                matchesFilter = MatchesLoweredFilter(box.node->name, box.node->address, loweredFilter);
                if (!matchesFilter) {
                    boxColor.w = 0.25F;
                }
            }

            drawList->AddRectFilled(ImVec2(boxX0, boxY0), ImVec2(boxX1, boxY1), ImColor(boxColor), 2.0F);
            drawList->AddRect(ImVec2(boxX0, boxY0), ImVec2(boxX1, boxY1), IM_COL32(0, 0, 0, 50), 2.0F);

            if (hasPenalties) {
                drawList->AddRect(ImVec2(boxX0, boxY0), ImVec2(boxX1, boxY1), IM_COL32(255, 230, 0, 255), 2.0F, 0,
                                  2.0F);
            }
            if (filterActive && matchesFilter) {
                drawList->AddRect(ImVec2(boxX0, boxY0), ImVec2(boxX1, boxY1), IM_COL32(50, 255, 255, 255), 2.0F, 0,
                                  1.5F);
            }

            ImGui::SetCursorScreenPos(ImVec2(boxX0, boxY0));
            const std::string btnId = std::format("##node_{}_{}", i, box.node->address);
            ImGui::InvisibleButton(btnId.c_str(), ImVec2(boxX1 - boxX0, boxY1 - boxY0));

            if (ImGui::IsItemHovered()) {
                drawList->AddRect(ImVec2(boxX0, boxY0), ImVec2(boxX1, boxY1), IM_COL32(255, 255, 255, 220), 2.0F, 0,
                                  2.0F);
                if (ImGui::BeginItemTooltip()) {
                    if (box.node->isInterrupt) {
                        ImGui::TextColored(ImVec4(1.0F, 0.4F, 0.4F, 1.0F), "[Interrupt Handler]");
                    }
                    ImGui::Text("%s ($%04X)", box.node->name.c_str(), box.node->address);
                    ImGui::Separator();
                    const double totalPct =
                        snapshot.totalCycles > 0 ? (100.0 * static_cast<double>(box.node->totalCycles) / static_cast<double>(snapshot.totalCycles)) : 0.0;
                    const double selfPct =
                        snapshot.totalCycles > 0 ? (100.0 * static_cast<double>(box.node->selfCycles) / static_cast<double>(snapshot.totalCycles)) : 0.0;
                    ImGui::Text("Total Cycles: %llu (%.2f%%)",
                                static_cast<unsigned long long>(box.node->totalCycles), totalPct);
                    ImGui::Text("Self Cycles:  %llu (%.2f%%)",
                                static_cast<unsigned long long>(box.node->selfCycles), selfPct);
                    ImGui::Text("Call Count:   %u", box.node->callCount);
                    if (box.node->pageCrossPenalties > 0) {
                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(1.0F, 0.85F, 0.2F, 1.0F),
                                           "⚠️ %u page cross penalties (+%u cycles in indexed modes)",
                                           box.node->pageCrossPenalties, box.node->pageCrossPenalties);
                    }
                    ImGui::Spacing();
                    ImGui::TextDisabled("Left-click: Zoom in | Right-click: Reset Zoom");
                    ImGui::EndTooltip();
                }
            }

            if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                if (box.node == activeRoot) {
                    if (!nextZoomPath.empty()) {
                        nextZoomPath.pop_back();
                        zoomChanged = true;
                    }
                } else {
                    std::vector<std::pair<uint16_t, bool>> suffix;
                    for (int idx = static_cast<int>(i); idx > 0; idx = boxes_[static_cast<size_t>(idx)].parentIdx) {
                        const auto& n = boxes_[static_cast<size_t>(idx)].node;
                        suffix.emplace_back(n->address, n->isInterrupt);
                    }
                    std::reverse(suffix.begin(), suffix.end());
                    nextZoomPath = zoomPath_;
                    nextZoomPath.insert(nextZoomPath.end(), suffix.begin(), suffix.end());
                    zoomChanged = true;
                }
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                nextZoomPath.clear();
                zoomChanged = true;
            }

            if ((boxX1 - boxX0) > 28.0F) {
                const double pct = snapshot.totalCycles > 0
                                       ? (100.0 * static_cast<double>(box.node->totalCycles) / static_cast<double>(snapshot.totalCycles))
                                       : 0.0;
                const std::string label = std::format(
                    "{} ({:.1f}%)", box.node->name.empty() ? FormatHex16(box.node->address) : box.node->name, pct);

                drawList->PushClipRect(ImVec2(boxX0 + 2.0F, boxY0), ImVec2(boxX1 - 2.0F, boxY1), true);
                const float textY = boxY0 + (kRowHeight - ImGui::GetFontSize()) * 0.5F;
                const ImU32 textCol = (filterActive && !matchesFilter) ? IM_COL32(60, 60, 60, 100)
                                                                       : IM_COL32(20, 20, 20, 240);
                drawList->AddText(ImVec2(boxX0 + 4.0F, textY), textCol, label.c_str());
                drawList->PopClipRect();
            }
        }

        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            nextZoomPath.clear();
            zoomChanged = true;
        }

        if (zoomChanged) {
            zoomPath_ = std::move(nextZoomPath);
        }

        ImGui::EndChild();
    }
    return actions;
}

}  // namespace GUI
