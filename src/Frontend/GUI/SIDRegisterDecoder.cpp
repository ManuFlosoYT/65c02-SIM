#include "Frontend/GUI/SIDRegisterDecoder.h"

#include <algorithm>
#include <format>

#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"

namespace GUI {

SIDFilterState DecodeSIDFilterState(uint8_t reg15, uint8_t reg16, uint8_t reg17, uint8_t reg18) noexcept {
    return SIDFilterState{
        .fc = static_cast<uint16_t>((reg15 & 0x07U) | (static_cast<uint16_t>(reg16) << 3U)),
        .resonance = static_cast<uint8_t>((reg17 >> 4U) & 0x0FU),
        .route1 = (reg17 & 0x01U) != 0,
        .route2 = (reg17 & 0x02U) != 0,
        .route3 = (reg17 & 0x04U) != 0,
        .mode3Off = (reg18 & 0x80U) != 0,
        .modeHP = (reg18 & 0x40U) != 0,
        .modeBP = (reg18 & 0x20U) != 0,
        .modeLP = (reg18 & 0x10U) != 0,
        .volume = static_cast<uint8_t>(reg18 & 0x0FU),
    };
}

SIDFilterState DecodeSIDFilterState(const Hardware::SID& sid) {
    return DecodeSIDFilterState(sid.GetRegister(0x15), sid.GetRegister(0x16),
                                sid.GetRegister(0x17), sid.GetRegister(0x18));
}

std::string GetSIDWaveformText(uint8_t control) {
    std::string wave;
    if ((control & 0x10U) != 0) {
        wave += "TRI";
    }
    if ((control & 0x20U) != 0) {
        if (!wave.empty()) {
            wave += " + ";
        }
        wave += "SAW";
    }
    if ((control & 0x40U) != 0) {
        if (!wave.empty()) {
            wave += " + ";
        }
        wave += "PULSE";
    }
    if ((control & 0x80U) != 0) {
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

std::string FormatMidiNoteName(int midiNote, bool padNaturalWithDash) {
    static constexpr std::array<const char*, 12> kCompactNames = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    static constexpr std::array<const char*, 12> kTrackerNames = {
        "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"
    };
    const int nInOct = ((midiNote % 12) + 12) % 12;
    const int oct = (midiNote / 12) - 1;
    const char* name = (padNaturalWithDash ? kTrackerNames : kCompactNames).at(static_cast<size_t>(nInOct));
    return std::format("{}{}", name, oct);
}

void DrawSIDColoredText(const ImVec4& color, std::string_view text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopStyleColor();
}

bool DrawSIDStatusPill(const char* label, bool active, bool interactive, float padX) {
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
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(padX, 1.5F));

    const bool clicked = ImGui::Button(label);

    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(5);
    return interactive && clicked;
}

void DrawSIDMuteSoloButtons(Hardware::SID& sid, int voiceIndex) {
    ImGui::PushID(voiceIndex);
    const bool isMuted = sid.IsVoiceMuted(voiceIndex);
    const bool isSolo = sid.IsVoiceSolo(voiceIndex);

    if (isMuted) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85F, 0.20F, 0.20F, 0.9F));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95F, 0.30F, 0.30F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75F, 0.15F, 0.15F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 1.0F, 1.0F, 1.0F));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::BorderSubtle);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::BorderSubtle);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0F, 0.0F));
    if (ImGui::SmallButton("M")) {
        sid.SetVoiceMute(voiceIndex, !isMuted);
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(isMuted ? "Unmute this voice" : "Mute this voice");
        ImGui::EndTooltip();
    }

    ImGui::SameLine(0.0F, 2.0F);

    if (isSolo) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.90F, 0.70F, 0.10F, 0.9F));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.00F, 0.80F, 0.20F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.80F, 0.60F, 0.05F, 1.0F));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1F, 0.1F, 0.1F, 1.0F));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::Surface);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Theme::BorderSubtle);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, Theme::BorderSubtle);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0F, 0.0F));
    if (ImGui::SmallButton("S")) {
        sid.SetVoiceSolo(voiceIndex, !isSolo);
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(isSolo ? "Unsolo this voice" : "Solo this voice");
        ImGui::EndTooltip();
    }
    ImGui::PopID();
}

void DrawSIDSpectrumBars(const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                         const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakHold,
                         std::array<float, SIDAudioAnalyzer::NUM_BANDS>& peakTimers,
                         const SpectrumBarStyle& style) {
    const float availW = ImGui::GetContentRegionAvail().x;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    SIDAudioAnalyzer::UpdatePeakHold(spectrum, peakHold, peakTimers, ImGui::GetIO().DeltaTime);

    drawList->AddRectFilled(p0, ImVec2(p0.x + availW, p0.y + style.barHeight), ImColor(Theme::Surface));
    if (style.drawBorder) {
        drawList->AddRect(p0, ImVec2(p0.x + availW, p0.y + style.barHeight), ImColor(Theme::BorderSubtle));
    }

    const float barW = (availW - 4.0F) / static_cast<float>(SIDAudioAnalyzer::NUM_BANDS);
    const float maxH = style.barHeight - (style.verticalPad * 2.0F);
    for (size_t i = 0; i < SIDAudioAnalyzer::NUM_BANDS; ++i) {
        const float val = spectrum.at(i);
        const float h = (val > 0.01F) ? std::max(style.minBarHeight, val * maxH) : 0.0F;
        const float bx0 = p0.x + 2.0F + (static_cast<float>(i) * barW);
        const float bx1 = bx0 + barW - 1.0F;
        const float by1 = p0.y + style.barHeight - style.verticalPad;

        if (h > 0.0F) {
            const auto& shares = voiceShares.at(i);
            float curBottom = by1;
            const float topY = by1 - h;
            for (size_t v = 0; v < 3; ++v) {
                const float segH = h * shares.at(v);
                if (segH > 0.0F) {
                    const float nextY = (v == 2) ? topY : std::max(topY, curBottom - segH);
                    drawList->AddRectFilled(ImVec2(bx0, nextY), ImVec2(bx1, curBottom), kSidVoiceColors.at(v));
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
