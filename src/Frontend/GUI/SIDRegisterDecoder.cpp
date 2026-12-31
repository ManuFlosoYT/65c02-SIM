#include "Frontend/GUI/SIDRegisterDecoder.h"

#include <algorithm>
#include <array>

#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI {

SIDFilterState DecodeSIDFilterState(uint8_t reg15, uint8_t reg16, uint8_t reg17, uint8_t reg18) noexcept {
    using namespace Hardware::SidConstants;
    return SIDFilterState{
        .fc = static_cast<uint16_t>((reg15 & 0x07U) | (static_cast<uint16_t>(reg16) << 3U)),
        .resonance = static_cast<uint8_t>((reg17 >> 4U) & 0x0FU),
        .route1 = (reg17 & 0x01U) != 0,
        .route2 = (reg17 & 0x02U) != 0,
        .route3 = (reg17 & 0x04U) != 0,
        .mode3Off = (reg18 & kMode3Off) != 0,
        .modeHP = (reg18 & kModeHP) != 0,
        .modeBP = (reg18 & kModeBP) != 0,
        .modeLP = (reg18 & kModeLP) != 0,
        .volume = static_cast<uint8_t>(reg18 & 0x0FU),
    };
}

SIDFilterState DecodeSIDFilterState(const Hardware::SID& sid) {
    using namespace Hardware::SidConstants;
    return DecodeSIDFilterState(sid.GetRegister(kRegFilterFcLo), sid.GetRegister(kRegFilterFcHi),
                                sid.GetRegister(kRegFilterResFilt), sid.GetRegister(kRegFilterModeVol));
}

std::string GetSIDWaveformText(uint8_t control) {
    using namespace Hardware::SidConstants;
    std::string wave;
    if ((control & kCtrlTriangle) != 0) {
        wave += "TRI";
    }
    if ((control & kCtrlSawtooth) != 0) {
        if (!wave.empty()) {
            wave += " + ";
        }
        wave += "SAW";
    }
    if ((control & kCtrlPulse) != 0) {
        if (!wave.empty()) {
            wave += " + ";
        }
        wave += "PULSE";
    }
    if ((control & kCtrlNoise) != 0) {
        if (!wave.empty()) {
            wave += " + ";
        }
        wave += "NOISE";
    }
    if (wave.empty()) {
        wave = "OFF";
    }
    return wave;
}

bool DrawSIDStatusPill(const char* label, bool active, bool interactive, float padX, float uiScale) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::AccentActive);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::AccentActive);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::AccentActive);
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::AccentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImColor(Theme::LcdPetroleumBg).Value);
    } else {
        const ImVec4 hoverCol = interactive ? Theme::BorderSubtle : Theme::Surface;
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hoverCol);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, hoverCol);
        ImGui::PushStyleColor(ImGuiCol_Border, Theme::BorderSubtle);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0F * uiScale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padX, 1.5F * uiScale));

    const bool clicked = ImGui::Button(label);

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(5);
    return interactive && clicked;
}

void DrawSIDMuteSoloButtons(Hardware::SID& sid, int voiceIndex, float uiScale) {
    ImGui::PushID(voiceIndex);
    const bool isMuted = sid.IsVoiceMuted(voiceIndex);
    const bool isSolo = sid.IsVoiceSolo(voiceIndex);

    bool muteClicked = false;
    bool soloClicked = false;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0F * uiScale, 0.0F));
    DrawMuteSoloButtons("sidv", isMuted, isSolo, muteClicked, soloClicked, true);
    ImGui::PopStyleVar();
    if (muteClicked) {
        sid.SetVoiceMute(voiceIndex, !isMuted);
    }
    if (soloClicked) {
        sid.SetVoiceSolo(voiceIndex, !isSolo);
    }
    ImGui::PopID();
}

void DrawSIDSpectrumBars(const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                         const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakHold,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakTimers,
                         const SpectrumBarStyle& style,
                         float uiScale) {
    const float availW = ImGui::GetContentRegionAvail().x;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    SIDAudioAnalyzer::UpdatePeakHold(spectrum, peakHold, peakTimers, ImGui::GetIO().DeltaTime);

    drawList->AddRectFilled(p0, ImVec2(p0.x + availW, p0.y + style.barHeight), ImColor(Theme::Surface));
    if (style.drawBorder) {
        drawList->AddRect(p0, ImVec2(p0.x + availW, p0.y + style.barHeight), ImColor(Theme::BorderSubtle));
    }

    const float margin = 2.0F * uiScale;
    const float barGap = std::max(1.0F, 1.0F * uiScale);
    const float barW = (availW - (margin * 2.0F)) / static_cast<float>(SIDAudioAnalyzer::NUM_BANDS);
    const float maxH = style.barHeight - (style.verticalPad * 2.0F);
    for (size_t i = 0; i < SIDAudioAnalyzer::NUM_BANDS; ++i) {
        const float val = spectrum.at(i);
        const float h = (val > 0.01F) ? std::max(style.minBarHeight, val * maxH) : 0.0F;
        const float bx0 = p0.x + margin + (static_cast<float>(i) * barW);
        const float bx1 = bx0 + barW - barGap;
        const float by1 = p0.y + style.barHeight - style.verticalPad;

        if (h > 0.0F) {
            const auto& shares = voiceShares.at(i);
            float curBottom = by1;
            const float topY = by1 - h;
            for (size_t v = 0; v < Hardware::SidConstants::kMaxVoices; ++v) {
                const float segH = h * shares.at(v);
                if (segH > 0.0F) {
                    const float nextY = (v == Hardware::SidConstants::kMaxVoices - 1U) ? topY : std::max(topY, curBottom - segH);
                    drawList->AddRectFilled(ImVec2(bx0, nextY), ImVec2(bx1, curBottom), Theme::SidVoiceColors.at(v));
                    curBottom = nextY;
                }
            }
        }

        const float peakH = std::clamp(peakHold.at(i) * maxH, 0.0F, maxH);
        if (peakH > style.minPeakHeight) {
            const float peakY = by1 - peakH;
            drawList->AddLine(ImVec2(bx0, peakY), ImVec2(bx1, peakY),
                              IM_COL32(255, 255, 255, style.peakLineAlpha), style.peakLineThickness);
        }
    }
    ImGui::Dummy(ImVec2(availW, style.barHeight + style.dummyExtraHeight));
}

}  // namespace GUI
