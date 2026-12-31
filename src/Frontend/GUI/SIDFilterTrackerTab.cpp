#include "Frontend/GUI/SIDFilterTrackerTab.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>
#include <vector>

#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/SIDAudioAnalyzer.h"
#include "Frontend/GUI/SIDRegisterDecoder.h"
#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI {

namespace {

template <typename... Args>
void DrawFormattedColoredText(const ImVec4& color, std::format_string<Args...> fmt, Args&&... args) {
    std::array<char, 32> buf{};
    const auto res = std::format_to_n(buf.data(), buf.size() - 1, fmt, std::forward<Args>(args)...);
    const size_t len = std::min(static_cast<size_t>(res.size), buf.size() - 1);
    buf.at(len) = '\0';
    DrawColoredText(color, std::string_view(buf.data(), len));
}

}  // namespace

void SIDFilterTrackerTab::Draw(Hardware::SID& sid, float uiScale) {
    using namespace Hardware::SidConstants;
    ImGui::PushID("FilterAndRegistersTab");

    const uint8_t reg17 = sid.GetRegister(kRegFilterResFilt);
    const uint8_t reg18 = sid.GetRegister(kRegFilterModeVol);
    const SIDFilterState filter = DecodeSIDFilterState(sid);

    const Hardware::SIDModel model = sid.GetModel();
    if (!filterCacheValid_ ||
        cachedFc_ != filter.fc ||
        cachedRes_ != filter.resonance ||
        cachedModel_ != model ||
        cachedLP_ != filter.modeLP ||
        cachedBP_ != filter.modeBP ||
        cachedHP_ != filter.modeHP) {
        cachedFilterResp_ = SIDAudioAnalyzer::ComputeFilterResponse(
            filter.fc, filter.resonance, model, filter.modeLP, filter.modeBP, filter.modeHP);
        cachedFc_ = filter.fc;
        cachedRes_ = filter.resonance;
        cachedModel_ = model;
        cachedLP_ = filter.modeLP;
        cachedBP_ = filter.modeBP;
        cachedHP_ = filter.modeHP;
        filterCacheValid_ = true;
    }
    const auto& filterResp = cachedFilterResp_;
    const double cutoffHz = filterResp.cutoffHz;

    const float availW = ImGui::GetContentRegionAvail().x;
    const float graphH = 70.0F * uiScale;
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
        drawList->AddText(ImVec2(gx + (2.0F * uiScale), p0.y + (2.0F * uiScale)), IM_COL32(160, 175, 190, 110), label);
    }

    const float y0dB = p0.y + (18.0F / 42.0F) * graphH;
    drawList->AddLine(ImVec2(p0.x, y0dB), ImVec2(p0.x + availW, y0dB), IM_COL32(255, 255, 255, 30), 1.0F);
    drawList->AddText(ImVec2(p0.x + (3.0F * uiScale), y0dB - ImGui::GetFontSize()), IM_COL32(160, 175, 190, 100), "0 dB");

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
    drawList->AddText(ImVec2(fcX + (3.0F * uiScale), p1.y - ImGui::GetFontSize()), IM_COL32(255, 120, 120, 220), "fc");

    ImGui::Dummy(ImVec2(availW, graphH));

    ImGui::Spacing();
    const float gap = 4.0F * uiScale;
    const float pillPadX = 6.0F * uiScale;
    auto calcPillW = [pillPadX](const char* label) {
        return ImGui::CalcTextSize(label).x + (pillPadX * 2.0F);
    };
    const float modeGroupW = ImGui::CalcTextSize("Mode:").x + gap + calcPillW("LP") + gap + calcPillW("BP") + gap + calcPillW("HP");
    const float routeGroupW = ImGui::CalcTextSize("Route:").x + gap + calcPillW("F1") + gap + calcPillW("F2") + gap + calcPillW("F3") + gap + calcPillW("3 OFF");

    std::array<char, 32> cutoffBuf{};
    const auto cutoffRes = std::format_to_n(cutoffBuf.data(), cutoffBuf.size() - 1, "${:04X} ({}) ~{:.0f} Hz", filter.fc, filter.fc, cutoffHz);
    const std::string_view cutoffText(cutoffBuf.data(), std::min(static_cast<size_t>(cutoffRes.size), cutoffBuf.size() - 1));
    std::array<char, 32> resBuf{};
    const auto resRes = std::format_to_n(resBuf.data(), resBuf.size() - 1, "${:X} ({}/15)", filter.resonance, filter.resonance);
    const std::string_view resText(resBuf.data(), std::min(static_cast<size_t>(resRes.size), resBuf.size() - 1));
    std::array<char, 16> volBuf{};
    const auto volRes = std::format_to_n(volBuf.data(), volBuf.size() - 1, "${:X}", filter.volume);
    const std::string_view volText(volBuf.data(), std::min(static_cast<size_t>(volRes.size), volBuf.size() - 1));

    const float cutoffGroupW = ImGui::CalcTextSize("Cutoff:").x + gap + ImGui::CalcTextSize(cutoffText.data(), cutoffText.data() + cutoffText.size()).x;
    const float resGroupW = ImGui::CalcTextSize("Res:").x + gap + ImGui::CalcTextSize(resText.data(), resText.data() + resText.size()).x;
    const float volGroupW = ImGui::CalcTextSize("Vol:").x + gap + ImGui::CalcTextSize(volText.data(), volText.data() + volText.size()).x;

    WrappingRow controlRow;
    auto placeGroup = [&controlRow](float width, float spacing) {
        if (controlRow.currentX > 0.0F && (controlRow.currentX + spacing + width) <= controlRow.availWidth) {
            ImGui::SameLine(0.0F, spacing);
            controlRow.currentX += spacing + width;
            return;
        }
        controlRow.currentX = width;
    };

    placeGroup(modeGroupW, 0.0F);
    ImGui::BeginGroup();
    DrawColoredText(Theme::TextSecondary, "Mode:");
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("LP", filter.modeLP, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterModeVol, static_cast<uint8_t>(reg18 ^ kModeLP));
    }
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("BP", filter.modeBP, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterModeVol, static_cast<uint8_t>(reg18 ^ kModeBP));
    }
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("HP", filter.modeHP, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterModeVol, static_cast<uint8_t>(reg18 ^ kModeHP));
    }
    ImGui::EndGroup();

    placeGroup(routeGroupW, 14.0F * uiScale);
    ImGui::BeginGroup();
    DrawColoredText(Theme::TextSecondary, "Route:");
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("F1", filter.route1, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterResFilt, static_cast<uint8_t>(reg17 ^ 0x01U));
    }
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("F2", filter.route2, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterResFilt, static_cast<uint8_t>(reg17 ^ 0x02U));
    }
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("F3", filter.route3, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterResFilt, static_cast<uint8_t>(reg17 ^ 0x04U));
    }
    ImGui::SameLine(0.0F, gap);
    if (DrawSIDStatusPill("3 OFF", filter.mode3Off, true, pillPadX, uiScale)) {
        sid.EnqueueUIWrite(kRegFilterModeVol, static_cast<uint8_t>(reg18 ^ kMode3Off));
    }
    ImGui::EndGroup();

    placeGroup(cutoffGroupW, 14.0F * uiScale);
    ImGui::BeginGroup();
    DrawColoredText(Theme::TextSecondary, "Cutoff:");
    ImGui::SameLine(0.0F, gap);
    DrawColoredText(Theme::AccentActive, cutoffText);
    ImGui::EndGroup();

    placeGroup(resGroupW, 10.0F * uiScale);
    ImGui::BeginGroup();
    DrawColoredText(Theme::TextSecondary, "Res:");
    ImGui::SameLine(0.0F, gap);
    DrawColoredText(Theme::AccentActive, resText);
    ImGui::EndGroup();

    placeGroup(volGroupW, 10.0F * uiScale);
    ImGui::BeginGroup();
    DrawColoredText(Theme::TextSecondary, "Vol:");
    ImGui::SameLine(0.0F, gap);
    DrawColoredText(Theme::AccentActive, volText);
    ImGui::EndGroup();

    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Checkbox("Auto-scroll", &autoScroll_);
    ImGui::SameLine(0.0F, 12.0F * uiScale);
    if (ImGui::Button("Clear")) {
        sid.ClearTrackerLog();
    }
    ImGui::SameLine(0.0F, 12.0F * uiScale);

    sid.GetTrackerLog(frames_);
    DrawFormattedColoredText(Theme::TextSecondary, "Frames: {}", frames_.size());

    constexpr ImGuiTableFlags tableFlags =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX;

    if (ImGui::BeginTable("SIDTrackerTable", 21, tableFlags, ImVec2(0, 0))) {
        ImGui::TableSetupColumn("Frame", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V1 Note", ImGuiTableColumnFlags_WidthFixed, 44.0F * uiScale);
        ImGui::TableSetupColumn("V1 Freq", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V1 Wave", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V1 ADSR", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V1 PW", ImGuiTableColumnFlags_WidthFixed, 36.0F * uiScale);
        ImGui::TableSetupColumn("V2 Note", ImGuiTableColumnFlags_WidthFixed, 44.0F * uiScale);
        ImGui::TableSetupColumn("V2 Freq", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V2 Wave", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V2 ADSR", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V2 PW", ImGuiTableColumnFlags_WidthFixed, 36.0F * uiScale);
        ImGui::TableSetupColumn("V3 Note", ImGuiTableColumnFlags_WidthFixed, 44.0F * uiScale);
        ImGui::TableSetupColumn("V3 Freq", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V3 Wave", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V3 ADSR", ImGuiTableColumnFlags_WidthFixed, 42.0F * uiScale);
        ImGui::TableSetupColumn("V3 PW", ImGuiTableColumnFlags_WidthFixed, 36.0F * uiScale);
        ImGui::TableSetupColumn("FCut", ImGuiTableColumnFlags_WidthFixed, 36.0F * uiScale);
        ImGui::TableSetupColumn("Res", ImGuiTableColumnFlags_WidthFixed, 26.0F * uiScale);
        ImGui::TableSetupColumn("Route", ImGuiTableColumnFlags_WidthFixed, 36.0F * uiScale);
        ImGui::TableSetupColumn("Mode", ImGuiTableColumnFlags_WidthFixed, 36.0F * uiScale);
        ImGui::TableSetupColumn("Vol", ImGuiTableColumnFlags_WidthFixed, 26.0F * uiScale);
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(frames_.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const auto& frame = frames_.at(static_cast<size_t>(row));
                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                DrawFormattedColoredText(Theme::TextSecondary, "{:04X}", frame.frameNumber);

                for (size_t v = 0; v < kMaxVoices; ++v) {
                    const size_t base = v * kRegVoiceStride;
                    const ImVec4 voiceCol = ImColor(Theme::SidVoiceColors.at(v)).Value;

                    const uint16_t freq = static_cast<uint16_t>(
                        frame.registers.at(base + kRegFreqLo) |
                        (static_cast<uint16_t>(frame.registers.at(base + kRegFreqHi)) << 8U));
                    const bool freqChanged =
                        (frame.writeMask & ((1U << (base + kRegFreqLo)) | (1U << (base + kRegFreqHi)))) != 0;

                    ImGui::TableNextColumn();
                    if (freqChanged) {
                        if (const auto midiNote = SIDAudioAnalyzer::FrequencyToMidiNote(freq)) {
                            std::array<char, 16> noteBuf{};
                            DrawColoredText(voiceCol, FormatMidiNoteNameToBuf(*midiNote, true, noteBuf));
                        } else {
                            DrawColoredText(voiceCol, "---");
                        }
                    } else {
                        DrawColoredText(Theme::TextSecondary, "....");
                    }

                    ImGui::TableNextColumn();
                    if (freqChanged) {
                        DrawFormattedColoredText(voiceCol, "{:04X}", freq);
                    } else {
                        DrawColoredText(Theme::TextSecondary, "....");
                    }

                    ImGui::TableNextColumn();
                    const uint8_t ctrl = frame.registers.at(base + kRegControl);
                    if ((frame.writeMask & (1U << (base + kRegControl))) != 0) {
                        DrawFormattedColoredText(voiceCol, "{:02X} {}", ctrl, (ctrl & kCtrlGate) != 0 ? "G" : ".");
                    } else {
                        DrawColoredText(Theme::TextSecondary, ".. .");
                    }

                    ImGui::TableNextColumn();
                    if ((frame.writeMask & ((1U << (base + kRegAttackDecay)) | (1U << (base + kRegSustainRelease)))) != 0) {
                        DrawFormattedColoredText(voiceCol, "{:02X}{:02X}", frame.registers.at(base + kRegAttackDecay),
                                                 frame.registers.at(base + kRegSustainRelease));
                    } else {
                        DrawColoredText(Theme::TextSecondary, "....");
                    }

                    ImGui::TableNextColumn();
                    if ((frame.writeMask & ((1U << (base + kRegPwLo)) | (1U << (base + kRegPwHi)))) != 0) {
                        const uint16_t pw = static_cast<uint16_t>(
                            frame.registers.at(base + kRegPwLo) |
                            ((frame.registers.at(base + kRegPwHi) & 0x0FU) << 8U));
                        DrawFormattedColoredText(voiceCol, "{:03X}", pw);
                    } else {
                        DrawColoredText(Theme::TextSecondary, "...");
                    }
                }

                const ImVec4 filterCol = Theme::AccentActive;
                const SIDFilterState rowFilter = DecodeSIDFilterState(
                    frame.registers.at(kRegFilterFcLo), frame.registers.at(kRegFilterFcHi),
                    frame.registers.at(kRegFilterResFilt), frame.registers.at(kRegFilterModeVol));

                ImGui::TableNextColumn();
                if ((frame.writeMask & ((1U << kRegFilterFcLo) | (1U << kRegFilterFcHi))) != 0) {
                    DrawFormattedColoredText(filterCol, "{:03X}", rowFilter.fc);
                } else {
                    DrawColoredText(Theme::TextSecondary, "...");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << kRegFilterResFilt)) != 0) {
                    DrawFormattedColoredText(filterCol, "{:X}", rowFilter.resonance);
                } else {
                    DrawColoredText(Theme::TextSecondary, ".");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << kRegFilterResFilt)) != 0) {
                    const std::array<char, 4> routeBuf = {
                        rowFilter.route1 ? '1' : '-',
                        rowFilter.route2 ? '2' : '-',
                        rowFilter.route3 ? '3' : '-',
                        '\0',
                    };
                    DrawColoredText(filterCol, std::string_view(routeBuf.data(), 3));
                } else {
                    DrawColoredText(Theme::TextSecondary, "...");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << kRegFilterModeVol)) != 0) {
                    const std::array<char, 5> modeBuf = {
                        rowFilter.modeLP ? 'L' : '-',
                        rowFilter.modeBP ? 'B' : '-',
                        rowFilter.modeHP ? 'H' : '-',
                        rowFilter.mode3Off ? '3' : '-',
                        '\0',
                    };
                    DrawColoredText(filterCol, std::string_view(modeBuf.data(), 4));
                } else {
                    DrawColoredText(Theme::TextSecondary, "....");
                }

                ImGui::TableNextColumn();
                if ((frame.writeMask & (1U << kRegFilterModeVol)) != 0) {
                    DrawFormattedColoredText(filterCol, "{:X}", rowFilter.volume);
                } else {
                    DrawColoredText(Theme::TextSecondary, ".");
                }
            }
        }

        if (autoScroll_ && !frames_.empty() &&
            (frames_.size() > lastFrameCount_ || ImGui::GetScrollY() >= ImGui::GetScrollMaxY())) {
            ImGui::SetScrollHereY(1.0F);
        }
        lastFrameCount_ = frames_.size();

        ImGui::EndTable();
    }

    ImGui::PopID();
}

}  // namespace GUI
