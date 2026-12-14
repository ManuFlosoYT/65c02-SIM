#include "Frontend/GUI/SIDFilterTrackerTab.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "Frontend/GUI/SIDAudioAnalyzer.h"
#include "Frontend/GUI/SIDRegisterDecoder.h"
#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"

namespace GUI {

void SIDFilterTrackerTab::Draw(Hardware::SID& sid) {
    ImGui::PushID("FilterAndRegistersTab");

    const uint8_t reg17 = sid.GetRegister(0x17);
    const uint8_t reg18 = sid.GetRegister(0x18);
    const SIDFilterState filter = DecodeSIDFilterState(sid);

    const auto filterResp = SIDAudioAnalyzer::ComputeFilterResponse(
        filter.fc, filter.resonance, sid.GetModel(), filter.modeLP, filter.modeBP, filter.modeHP);
    const double cutoffHz = filterResp.cutoffHz;

    const float availW = ImGui::GetContentRegionAvail().x;
    constexpr float graphH = 70.0F;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1 = ImVec2(p0.x + availW, p0.y + graphH);
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(p0, p1, ImColor(Theme::Surface));
    drawList->AddRect(p0, p1, ImColor(Theme::BorderSubtle));

    constexpr std::array<std::pair<double, const char*>, 3> GRID_FREQS = {{
        {100.0, "100Hz"},
        {1000.0, "1kHz"},
        {10000.0, "10kHz"}
    }};
    for (const auto& [gridF, label] : GRID_FREQS) {
        const double t = std::log10(gridF / 20.0) / 3.0;
        const float gx = p0.x + static_cast<float>(t) * availW;
        drawList->AddLine(ImVec2(gx, p0.y), ImVec2(gx, p1.y), IM_COL32(255, 255, 255, 25), 1.0F);
        drawList->AddText(ImVec2(gx + 2.0F, p0.y + 2.0F), IM_COL32(160, 175, 190, 110), label);
    }

    const float y0dB = p0.y + (18.0F / 42.0F) * graphH;
    drawList->AddLine(ImVec2(p0.x, y0dB), ImVec2(p0.x + availW, y0dB), IM_COL32(255, 255, 255, 30), 1.0F);
    drawList->AddText(ImVec2(p0.x + 3.0F, y0dB - 12.0F), IM_COL32(160, 175, 190, 100), "0 dB");

    constexpr size_t POINT_COUNT = SIDAudioAnalyzer::FILTER_POINTS;
    std::array<ImVec2, POINT_COUNT> curvePoints{};
    for (size_t i = 0; i < POINT_COUNT; ++i) {
        const double t = static_cast<double>(i) / 99.0;
        curvePoints.at(i) = ImVec2(p0.x + static_cast<float>(t) * availW, p0.y + filterResp.yNorms.at(i) * graphH);
    }

    const ImU32 fillCol = ImColor(Theme::AccentPrimary.x, Theme::AccentPrimary.y, Theme::AccentPrimary.z, 0.20F);
    for (size_t i = 0; i < POINT_COUNT - 1; ++i) {
        drawList->AddQuadFilled(ImVec2(curvePoints.at(i).x, p1.y), curvePoints.at(i),
                                curvePoints.at(i + 1), ImVec2(curvePoints.at(i + 1).x, p1.y), fillCol);
    }
    drawList->AddPolyline(curvePoints.data(), static_cast<int>(POINT_COUNT), ImColor(Theme::AccentPrimary), 0, 2.0F);

    const double cutoffT = std::clamp(std::log10(cutoffHz / 20.0) / 3.0, 0.0, 1.0);
    const float fcX = p0.x + static_cast<float>(cutoffT) * availW;
    drawList->AddLine(ImVec2(fcX, p0.y), ImVec2(fcX, p1.y), IM_COL32(255, 90, 90, 220), 1.5F);
    drawList->AddText(ImVec2(fcX + 3.0F, p1.y - 14.0F), IM_COL32(255, 120, 120, 220), "fc");

    ImGui::Dummy(ImVec2(availW, graphH));

    ImGui::Spacing();
    DrawSIDColoredText(Theme::TextSecondary, "Mode:");
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("LP", filter.modeLP)) {
        sid.EnqueueUIWrite(0x18, static_cast<uint8_t>(reg18 ^ 0x10U));
    }
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("BP", filter.modeBP)) {
        sid.EnqueueUIWrite(0x18, static_cast<uint8_t>(reg18 ^ 0x20U));
    }
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("HP", filter.modeHP)) {
        sid.EnqueueUIWrite(0x18, static_cast<uint8_t>(reg18 ^ 0x40U));
    }

    ImGui::SameLine(0.0F, 14.0F);
    DrawSIDColoredText(Theme::TextSecondary, "Route:");
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("F1", filter.route1)) {
        sid.EnqueueUIWrite(0x17, static_cast<uint8_t>(reg17 ^ 0x01U));
    }
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("F2", filter.route2)) {
        sid.EnqueueUIWrite(0x17, static_cast<uint8_t>(reg17 ^ 0x02U));
    }
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("F3", filter.route3)) {
        sid.EnqueueUIWrite(0x17, static_cast<uint8_t>(reg17 ^ 0x04U));
    }
    ImGui::SameLine(0.0F, 4.0F);
    if (DrawSIDStatusPill("3 OFF", filter.mode3Off)) {
        sid.EnqueueUIWrite(0x18, static_cast<uint8_t>(reg18 ^ 0x80U));
    }

    ImGui::SameLine(0.0F, 14.0F);
    DrawSIDColoredText(Theme::TextSecondary, "Cutoff:");
    ImGui::SameLine(0.0F, 4.0F);
    DrawSIDColoredText(Theme::AccentActive, std::format("${:04X} ({}) ~{:.0f} Hz", filter.fc, filter.fc, cutoffHz));

    ImGui::SameLine(0.0F, 10.0F);
    DrawSIDColoredText(Theme::TextSecondary, "Res:");
    ImGui::SameLine(0.0F, 4.0F);
    DrawSIDColoredText(Theme::AccentActive, std::format("${:X} ({}/15)", filter.resonance, filter.resonance));

    ImGui::SameLine(0.0F, 10.0F);
    DrawSIDColoredText(Theme::TextSecondary, "Vol:");
    ImGui::SameLine(0.0F, 4.0F);
    DrawSIDColoredText(Theme::AccentActive, std::format("${:X}", filter.volume));

    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Checkbox("Auto-scroll", &autoScroll_);
    ImGui::SameLine(0.0F, 12.0F);
    if (ImGui::Button("Clear")) {
        sid.ClearTrackerLog();
    }
    ImGui::SameLine(0.0F, 12.0F);

    std::vector<Hardware::SIDTrackerFrame> frames;
    sid.GetTrackerLog(frames);
    DrawSIDColoredText(Theme::TextSecondary, std::format("Frames: {}", frames.size()));

    constexpr ImGuiTableFlags tableFlags =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("SIDTrackerTable", 21, tableFlags, ImVec2(0, 0))) {
        ImGui::TableSetupColumn("Frame", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V1 Note", ImGuiTableColumnFlags_WidthFixed, 44.0F);
        ImGui::TableSetupColumn("V1 Freq", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V1 Wave", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V1 ADSR", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V1 PW", ImGuiTableColumnFlags_WidthFixed, 36.0F);
        ImGui::TableSetupColumn("V2 Note", ImGuiTableColumnFlags_WidthFixed, 44.0F);
        ImGui::TableSetupColumn("V2 Freq", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V2 Wave", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V2 ADSR", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V2 PW", ImGuiTableColumnFlags_WidthFixed, 36.0F);
        ImGui::TableSetupColumn("V3 Note", ImGuiTableColumnFlags_WidthFixed, 44.0F);
        ImGui::TableSetupColumn("V3 Freq", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V3 Wave", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V3 ADSR", ImGuiTableColumnFlags_WidthFixed, 42.0F);
        ImGui::TableSetupColumn("V3 PW", ImGuiTableColumnFlags_WidthFixed, 36.0F);
        ImGui::TableSetupColumn("FCut", ImGuiTableColumnFlags_WidthFixed, 36.0F);
        ImGui::TableSetupColumn("Res", ImGuiTableColumnFlags_WidthFixed, 26.0F);
        ImGui::TableSetupColumn("Route", ImGuiTableColumnFlags_WidthFixed, 36.0F);
        ImGui::TableSetupColumn("Mode", ImGuiTableColumnFlags_WidthFixed, 36.0F);
        ImGui::TableSetupColumn("Vol", ImGuiTableColumnFlags_WidthFixed, 26.0F);
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(frames.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const auto& frame = frames.at(static_cast<size_t>(row));
                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                DrawSIDColoredText(Theme::TextSecondary, std::format("{:04X}", frame.frameNumber));

                for (size_t v = 0; v < 3; ++v) {
                    const size_t base = v * 7U;
                    const ImVec4 voiceCol = ImColor(kSidVoiceColors.at(v)).Value;

                    const uint16_t freq = static_cast<uint16_t>(
                        frame.registers.at(base) | (static_cast<uint16_t>(frame.registers.at(base + 1)) << 8U));
                    const bool freqChanged = (frame.writeMask & ((1U << base) | (1U << (base + 1)))) != 0;

                    ImGui::TableNextColumn();
                    if (freqChanged) {
                        if (const auto midiNote = SIDAudioAnalyzer::FrequencyToMidiNote(freq)) {
                            DrawSIDColoredText(voiceCol, FormatMidiNoteName(*midiNote, true));
                        } else {
                            DrawSIDColoredText(voiceCol, "---");
                        }
                    } else {
                        DrawSIDColoredText(Theme::TextSecondary, "....");
                    }

                    ImGui::TableNextColumn();
                    if (freqChanged) {
                        DrawSIDColoredText(voiceCol, std::format("{:04X}", freq));
                    } else {
                        DrawSIDColoredText(Theme::TextSecondary, "....");
                    }

                    ImGui::TableNextColumn();
                    const uint8_t ctrl = frame.registers.at(base + 4);
                    if ((frame.writeMask & (1U << (base + 4))) != 0) {
                        DrawSIDColoredText(voiceCol, std::format("{:02X} {}", ctrl, (ctrl & 0x01U) != 0 ? "G" : "."));
                    } else {
                        DrawSIDColoredText(Theme::TextSecondary, ".. .");
                    }

                    ImGui::TableNextColumn();
                    if ((frame.writeMask & ((1U << (base + 5)) | (1U << (base + 6)))) != 0) {
                        DrawSIDColoredText(voiceCol, std::format("{:02X}{:02X}", frame.registers.at(base + 5),
                                                                 frame.registers.at(base + 6)));
                    } else {
                        DrawSIDColoredText(Theme::TextSecondary, "....");
                    }

                    ImGui::TableNextColumn();
                    if ((frame.writeMask & ((1U << (base + 2)) | (1U << (base + 3)))) != 0) {
                        const uint16_t pw = static_cast<uint16_t>(
                            frame.registers.at(base + 2) | ((frame.registers.at(base + 3) & 0x0FU) << 8U));
                        DrawSIDColoredText(voiceCol, std::format("{:03X}", pw));
                    } else {
                        DrawSIDColoredText(Theme::TextSecondary, "...");
                    }
                }

                const ImVec4 filterCol = Theme::AccentActive;
                const SIDFilterState rowFilter = DecodeSIDFilterState(
                    frame.registers.at(0x15), frame.registers.at(0x16),
                    frame.registers.at(0x17), frame.registers.at(0x18));

                ImGui::TableNextColumn();
                if ((frame.writeMask & ((1U << 0x15) | (1U << 0x16))) != 0) {
                    DrawSIDColoredText(filterCol, std::format("{:03X}", rowFilter.fc));
                } else {
                    DrawSIDColoredText(Theme::TextSecondary, "...");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << 0x17)) != 0) {
                    DrawSIDColoredText(filterCol, std::format("{:X}", rowFilter.resonance));
                } else {
                    DrawSIDColoredText(Theme::TextSecondary, ".");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << 0x17)) != 0) {
                    std::string route;
                    route.reserve(3);
                    route += rowFilter.route1 ? '1' : '-';
                    route += rowFilter.route2 ? '2' : '-';
                    route += rowFilter.route3 ? '3' : '-';
                    DrawSIDColoredText(filterCol, route);
                } else {
                    DrawSIDColoredText(Theme::TextSecondary, "...");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << 0x18)) != 0) {
                    std::string mode;
                    mode.reserve(4);
                    mode += rowFilter.modeLP ? 'L' : '-';
                    mode += rowFilter.modeBP ? 'B' : '-';
                    mode += rowFilter.modeHP ? 'H' : '-';
                    mode += rowFilter.mode3Off ? '3' : '-';
                    DrawSIDColoredText(filterCol, mode);
                } else {
                    DrawSIDColoredText(Theme::TextSecondary, "....");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << 0x18)) != 0) {
                    DrawSIDColoredText(filterCol, std::format("{:X}", rowFilter.volume));
                } else {
                    DrawSIDColoredText(Theme::TextSecondary, ".");
                }
            }
        }

        if (autoScroll_ && !frames.empty() &&
            (frames.size() > lastFrameCount_ || ImGui::GetScrollY() >= ImGui::GetScrollMaxY())) {
            ImGui::SetScrollHereY(1.0F);
        }
        lastFrameCount_ = frames.size();

        ImGui::EndTable();
    }

    ImGui::PopID();
}

}  // namespace GUI
