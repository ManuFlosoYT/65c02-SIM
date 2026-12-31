#include "Frontend/GUI/SIDSpectrumTab.h"

#include <imgui.h>

#include <algorithm>

#include "Frontend/GUI/SIDRegisterDecoder.h"
#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI {

void SIDSpectrumTab::Draw(Hardware::SID& sid,
                          const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                          const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                          bool shouldUpdate,
                          float uiScale) {
    ImGui::PushID("FullSpectrogramTab");
    ImGui::TextUnformatted("Mute/Solo:");
    for (int v = 0; v < static_cast<int>(Hardware::SidConstants::kMaxVoices); ++v) {
        ImGui::SameLine(0.0F, 12.0F * uiScale);
        ImGui::TextColored(ImColor(Theme::SidVoiceColors.at(static_cast<size_t>(v))).Value, "V%d", v + 1);
        ImGui::SameLine(0.0F, 4.0F * uiScale);
        DrawSIDMuteSoloButtons(sid, v, uiScale);
    }

    ImGui::Separator();

    ImGui::TextUnformatted("Frequency Spectrum:");
    const SpectrumBarStyle fullStyle{
        .barHeight = 42.0F * uiScale,
        .verticalPad = 3.0F * uiScale,
        .minBarHeight = 2.0F * uiScale,
        .minPeakHeight = 1.5F * uiScale,
        .peakLineThickness = std::max(1.0F, 1.5F * uiScale),
        .peakLineAlpha = 210,
        .drawBorder = true,
        .dummyExtraHeight = 4.0F * uiScale,
    };
    DrawSIDSpectrumBars(spectrum, voiceShares, fullPeakHold_, fullPeakTimers_, fullStyle, uiScale);

    ImGui::TextUnformatted("Waterfall Spectrogram (Time vs Freq):");
    if (shouldUpdate) {
        waterfallHead_ = (waterfallHead_ + kWaterfallRows - 1) % kWaterfallRows;
        auto& headRow = waterfallGrid_.at(static_cast<size_t>(waterfallHead_));
        for (size_t c = 0; c < kWaterfallCols; ++c) {
            headRow.at(c) = {spectrum.at(c), voiceShares.at(c)};
        }
    }

    const float availW = ImGui::GetContentRegionAvail().x;
    const ImVec2 wp0 = ImGui::GetCursorScreenPos();
    const float availH = ImGui::GetContentRegionAvail().y;
    const float totalWaterfallH = std::max(60.0F * uiScale, availH - (4.0F * uiScale));
    const float cellW = availW / static_cast<float>(kWaterfallCols);
    const float cellH = totalWaterfallH / static_cast<float>(kWaterfallRows);
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(wp0, ImVec2(wp0.x + availW, wp0.y + totalWaterfallH), IM_COL32(11, 29, 40, 220));
    drawList->AddRect(wp0, ImVec2(wp0.x + availW, wp0.y + totalWaterfallH), ImColor(Theme::BorderSubtle));

    struct RgbF {
        float r = 0.0F;
        float g = 0.0F;
        float b = 0.0F;
    };
    std::array<RgbF, Hardware::SidConstants::kMaxVoices> voiceRgb{};
    for (size_t v = 0; v < Hardware::SidConstants::kMaxVoices; ++v) {
        const ImU32 col = Theme::SidVoiceColors.at(v);
        voiceRgb.at(v) = {
            .r = static_cast<float>((col >> IM_COL32_R_SHIFT) & 0xFFU),
            .g = static_cast<float>((col >> IM_COL32_G_SHIFT) & 0xFFU),
            .b = static_cast<float>((col >> IM_COL32_B_SHIFT) & 0xFFU),
        };
    }

    for (int r = 0; r < kWaterfallRows; ++r) {
        const size_t ringRow = static_cast<size_t>((waterfallHead_ + r) % kWaterfallRows);
        const auto& rowData = waterfallGrid_.at(ringRow);
        const float cy0 = wp0.y + (static_cast<float>(r) * cellH);
        for (size_t c = 0; c < kWaterfallCols; ++c) {
            const auto& cell = rowData.at(c);
            const float val = cell.val;
            if (val <= 0.04F) {
                continue;
            }
            const float cx0 = wp0.x + (static_cast<float>(c) * cellW);
            const ImVec2 cp0(cx0 + 0.5F, cy0 + 0.5F);
            const ImVec2 cp1(cx0 + cellW - 0.5F, cy0 + cellH - 0.5F);

            const auto& shares = cell.voiceShares;
            const float rMix = (shares.at(0) * voiceRgb[0].r) + (shares.at(1) * voiceRgb[1].r) + (shares.at(2) * voiceRgb[2].r);
            const float gMix = (shares.at(0) * voiceRgb[0].g) + (shares.at(1) * voiceRgb[1].g) + (shares.at(2) * voiceRgb[2].g);
            const float bMix = (shares.at(0) * voiceRgb[0].b) + (shares.at(1) * voiceRgb[1].b) + (shares.at(2) * voiceRgb[2].b);

            const float intensity = std::clamp(val, 0.25F, 1.0F);
            const int alpha = static_cast<int>(std::clamp(160.0F + (val * 95.0F), 160.0F, 255.0F));
            const ImU32 cellColor = IM_COL32(
                static_cast<int>(rMix * intensity),
                static_cast<int>(gMix * intensity),
                static_cast<int>(bMix * intensity),
                alpha
            );
            drawList->AddRectFilled(cp0, cp1, cellColor);
        }
    }
    ImGui::Dummy(ImVec2(availW, totalWaterfallH));
    ImGui::PopID();
}

}  // namespace GUI
