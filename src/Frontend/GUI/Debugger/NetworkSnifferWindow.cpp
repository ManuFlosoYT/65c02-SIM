#include "Frontend/GUI/Debugger/NetworkSnifferWindow.h"

#include <imgui.h>

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/TrafficPayloadFormatter.h"
#include "Frontend/GUI/Style/Style.h"

namespace GUI {

namespace {

void DrawDirectionBadge(Hardware::TrafficDirection dir) {
    ImVec4 color{};
    const char* text = "";
    switch (dir) {
        case Hardware::TrafficDirection::TX:
            color = Theme::AccentPrimary;
            text = "TX";
            break;
        case Hardware::TrafficDirection::RX:
            color = Theme::AccentActive;
            text = "RX";
            break;
        case Hardware::TrafficDirection::NetTX:
            color = ImVec4(1.0F, 0.7F, 0.2F, 1.0F);
            text = "NET TX";
            break;
        case Hardware::TrafficDirection::NetRX:
            color = ImVec4(0.8F, 0.4F, 1.0F, 1.0F);
            text = "NET RX";
            break;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
}

const char* ChannelToString(Hardware::TrafficChannel ch) {
    switch (ch) {
        case Hardware::TrafficChannel::ATCommand:
            return "AT Cmd";
        case Hardware::TrafficChannel::ATResponse:
            return "AT Resp";
        case Hardware::TrafficChannel::DataPayload:
            return "Payload";
        case Hardware::TrafficChannel::TLS_HTTP:
            return "TLS/HTTP";
        case Hardware::TrafficChannel::System:
            return "System";
    }
    return "Unknown";
}

[[nodiscard]] bool MatchesDirection(SnifferDirectionFilter filter, Hardware::TrafficDirection dir) noexcept {
    switch (filter) {
        case SnifferDirectionFilter::All:
            return true;
        case SnifferDirectionFilter::TX:
            return dir == Hardware::TrafficDirection::TX;
        case SnifferDirectionFilter::RX:
            return dir == Hardware::TrafficDirection::RX;
        case SnifferDirectionFilter::NetTX:
            return dir == Hardware::TrafficDirection::NetTX;
        case SnifferDirectionFilter::NetRX:
            return dir == Hardware::TrafficDirection::NetRX;
    }
    return true;
}

}  // namespace

void NetworkSnifferPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    lastEsp_ = nullptr;
    lastVersion_ = UINT64_MAX;
    cachedPackets_.clear();
    cachedFilteredVersion_ = UINT64_MAX;
    cachedFilteredIndices_.clear();
    selectedPacketIndex_ = -1;
    cachedHexPacketIdx_ = -1;
    cachedHexVersion_ = UINT64_MAX;
    cachedHexLines_.clear();
}

void NetworkSnifferPanel::Reset() {
    OnBackendChanged(nullptr);
    filterDirection_ = SnifferDirectionFilter::All;
    searchFilter_.fill('\0');
    autoScroll_ = true;
}

void NetworkSnifferPanel::RefreshFilteredIndices() {
    const std::string_view searchStr(searchFilter_.data());
    if (cachedFilteredVersion_ == lastVersion_ &&
        cachedFilterDir_ == filterDirection_ &&
        cachedSearchFilter_ == searchStr) {
        return;
    }

    cachedFilteredIndices_.clear();
    cachedFilteredIndices_.reserve(cachedPackets_.size());
    for (size_t i = 0; i < cachedPackets_.size(); ++i) {
        const auto& pkt = cachedPackets_[i];
        if (!MatchesDirection(filterDirection_, pkt.direction)) {
            continue;
        }
        if (!searchStr.empty() &&
            pkt.tag.find(searchStr) == std::string::npos &&
            pkt.payload.find(searchStr) == std::string::npos) {
            continue;
        }
        cachedFilteredIndices_.push_back(i);
    }

    cachedFilteredVersion_ = lastVersion_;
    cachedFilterDir_ = filterDirection_;
    cachedSearchFilter_ = std::string(searchStr);
}

void NetworkSnifferPanel::RefreshHexDump(int packetIdx, std::string_view payload) {
    if (cachedHexPacketIdx_ == packetIdx && cachedHexVersion_ == lastVersion_) {
        return;
    }
    cachedHexLines_ = TrafficPayloadFormatter::FormatHexDumpLines(payload);
    cachedHexPacketIdx_ = packetIdx;
    cachedHexVersion_ = lastVersion_;
}

void NetworkSnifferPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }
    auto& esp = ctx.backend->GetESP8266();

    ImGui::BeginGroup();
    if (ImGui::Button("Clear")) {
        esp.ClearTrafficLog();
        selectedPacketIndex_ = -1;
        lastVersion_ = UINT64_MAX;
        cachedFilteredVersion_ = UINT64_MAX;
        cachedHexPacketIdx_ = -1;
        cachedHexLines_.clear();
    }
    ImGui::SameLine();

    const bool isPaused = esp.IsSnifferPaused();
    if (ImGui::Button(isPaused ? "Resume Capture" : "Pause Capture")) {
        esp.SetSnifferPaused(!isPaused);
    }
    ImGui::SameLine();

    ImGui::SetNextItemWidth(120.0F * ctx.uiScale);
    static constexpr std::array<const char*, 5> filterItems = {"All", "TX", "RX", "NET TX", "NET RX"};
    int filterIdx = static_cast<int>(filterDirection_);
    if (ImGui::Combo("Direction", &filterIdx, filterItems.data(), static_cast<int>(filterItems.size()))) {
        filterDirection_ = static_cast<SnifferDirectionFilter>(filterIdx);
    }
    ImGui::SameLine();

    ImGui::SetNextItemWidth(140.0F * ctx.uiScale);
    ImGui::InputTextWithHint("##Filter", "Filter text...", searchFilter_.data(), searchFilter_.size());
    ImGui::SameLine();

    ImGui::Checkbox("Auto-Scroll", &autoScroll_);
    ImGui::SameLine();

    bool bridgeEnabled = ctx.backend->IsACIAESPBridge();
    if (ImGui::Checkbox("Bridge ACIA <-> ESP8266", &bridgeEnabled)) {
        ctx.backend->SetACIAESPBridge(bridgeEnabled);
    }
    ImGui::EndGroup();

    ImGui::Separator();

    if (lastEsp_ != &esp) {
        lastEsp_ = &esp;
        lastVersion_ = UINT64_MAX;
        cachedPackets_.clear();
        cachedFilteredVersion_ = UINT64_MAX;
        cachedHexPacketIdx_ = -1;
    }
    esp.GetTrafficLogger().GetTrafficLogIfChanged(lastVersion_, cachedPackets_);
    RefreshFilteredIndices();
    const auto& packets = cachedPackets_;

    const float availH = ImGui::GetContentRegionAvail().y;
    const float tableH = availH * 0.58F;
    const float inspectH = availH - tableH - 8.0F;

    if (ImGui::BeginChild("PacketTableRegion", ImVec2(0, tableH), ImGuiChildFlags_Borders)) {
        constexpr ImGuiTableFlags tableFlags =
            ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
        if (ImGui::BeginTable("PacketsTable", 7, tableFlags)) {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 35.0F);
            ImGui::TableSetupColumn("Time (ms)", ImGuiTableColumnFlags_WidthFixed, 75.0F);
            ImGui::TableSetupColumn("Dir", ImGuiTableColumnFlags_WidthFixed, 60.0F);
            ImGui::TableSetupColumn("Channel", ImGuiTableColumnFlags_WidthFixed, 65.0F);
            ImGui::TableSetupColumn("Link", ImGuiTableColumnFlags_WidthFixed, 40.0F);
            ImGui::TableSetupColumn("Summary / Tag", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 55.0F);
            ImGui::TableHeadersRow();

            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(cachedFilteredIndices_.size()));
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const size_t idx = cachedFilteredIndices_[static_cast<size_t>(row)];
                    const auto& pkt = packets[idx];
                    ImGui::TableNextRow();

                    ImGui::TableNextColumn();
                    const std::string idStr = std::format("{}", idx + 1);
                    const bool isSelected = (selectedPacketIndex_ == static_cast<int>(idx));
                    if (ImGui::Selectable(idStr.c_str(), isSelected,
                                          ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
                        selectedPacketIndex_ = static_cast<int>(idx);
                    }

                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(pkt.timestampMs % 1000000));

                    ImGui::TableNextColumn();
                    DrawDirectionBadge(pkt.direction);

                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(ChannelToString(pkt.channel));

                    ImGui::TableNextColumn();
                    if (pkt.linkId >= 0) {
                        ImGui::Text("%d", pkt.linkId);
                    } else {
                        ImGui::TextDisabled("-");
                    }

                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(pkt.tag.c_str());

                    ImGui::TableNextColumn();
                    ImGui::Text("%zu B", pkt.payload.size());
                }
            }

            if (autoScroll_ && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                ImGui::SetScrollHereY(1.0F);
            }

            ImGui::EndTable();
        }
    }
    ImGui::EndChild();

    if (ImGui::BeginChild("PacketInspectorRegion", ImVec2(0, inspectH), ImGuiChildFlags_Borders)) {
        if (selectedPacketIndex_ >= 0 &&
            selectedPacketIndex_ < static_cast<int>(packets.size())) {
            const auto& sel = packets[static_cast<size_t>(selectedPacketIndex_)];

            ImGui::Text("Packet #%d | %s | %zu bytes", selectedPacketIndex_ + 1,
                        ChannelToString(sel.channel), sel.payload.size());
            ImGui::SameLine();
            DrawDirectionBadge(sel.direction);

            if (ImGui::BeginTabBar("InspectorTabs")) {
                if (ImGui::BeginTabItem("ASCII View")) {
                    ImGui::BeginChild("AsciiChild", ImVec2(0, 0), ImGuiChildFlags_None,
                                      ImGuiWindowFlags_HorizontalScrollbar);
                    ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextMain);
                    ImGui::TextUnformatted(sel.payload.c_str());
                    ImGui::PopStyleColor();
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Hex Dump")) {
                    ImGui::BeginChild("HexChild", ImVec2(0, 0), ImGuiChildFlags_None,
                                      ImGuiWindowFlags_HorizontalScrollbar);
                    if (sel.payload.empty()) {
                        ImGui::TextDisabled("Empty payload");
                    } else {
                        RefreshHexDump(selectedPacketIndex_, sel.payload);
                        ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
                        ImGuiListClipper hexClipper;
                        hexClipper.Begin(static_cast<int>(cachedHexLines_.size()));
                        while (hexClipper.Step()) {
                            for (int row = hexClipper.DisplayStart; row < hexClipper.DisplayEnd; ++row) {
                                ImGui::TextUnformatted(cachedHexLines_[static_cast<size_t>(row)].c_str());
                            }
                        }
                        ImGui::PopStyleColor();
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        } else {
            ImGui::TextDisabled("Select a packet above to inspect its payload.");
        }
    }
    ImGui::EndChild();
}

}  // namespace GUI
