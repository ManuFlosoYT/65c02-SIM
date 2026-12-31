#include "Frontend/GUI/SIDOscilloscopeTab.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/SIDRegisterDecoder.h"
#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"
#include "Hardware/Core/HardwareConstants.h"

using namespace Hardware;

namespace GUI {

namespace {

struct EffectiveADSR {
    uint8_t a = 0;
    uint8_t d = 0;
    uint8_t s = 0;
    uint8_t r = 0;
};

[[nodiscard]] EffectiveADSR ComputeEffectiveADSR(const Oscillator& voice) noexcept {
    return EffectiveADSR{
        .a = std::max(voice.env.attackRate, voice.env.targetAttackRate),
        .d = std::max(voice.env.decayRate, voice.env.targetDecayRate),
        .s = std::max(voice.env.sustainLevel, voice.env.targetSustainLevel),
        .r = std::max(voice.env.releaseRate, voice.env.targetReleaseRate),
    };
}

void DrawVoiceADSR(const Oscillator& voice, int voiceIndex, float width, float height, float uiScale) {
    const ImVec2 size(width, height);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1 = ImVec2(p0.x + size.x, p0.y + size.y);
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(p0, p1, ImColor(Theme::Surface));
    drawList->AddRect(p0, p1, ImColor(Theme::BorderSubtle), 2.0F * uiScale);

    const EffectiveADSR adsr = ComputeEffectiveADSR(voice);
    const uint8_t rateA = adsr.a;
    const uint8_t rateD = adsr.d;
    const uint8_t rateS = adsr.s;
    const uint8_t rateR = adsr.r;

    const float pad = 3.0F * uiScale;
    const float y0 = p1.y - pad;
    const float yPeak = p0.y + pad;
    const float x0 = p0.x + pad;
    const float x4 = p1.x - pad;
    const float totalW = x4 - x0;

    const bool isConfigured = (rateA != 0 || rateD != 0 || rateS != 0 || rateR != 0 || voice.env.level != 0);
    const ImU32 vCol = Theme::SidVoiceColors.at(static_cast<size_t>(voiceIndex));
    const ImU32 curveColor = Theme::WithAlpha(vCol, 0x70U);
    const float curveStroke = std::max(1.0F, 1.2F * uiScale);
    const float activeStroke = std::max(1.0F, 2.0F * uiScale);
    const float cursorStroke = std::max(1.0F, 1.5F * uiScale);

    if (!isConfigured) {
        drawList->AddLine(ImVec2(x0, y0), ImVec2(x4, y0), IM_COL32(110, 130, 150, 160), curveStroke);
        ImGui::Dummy(size);
        return;
    }

    const float weightA = 1.0F + (static_cast<float>(rateA) * 1.8F);
    const float weightD = 1.0F + (static_cast<float>(rateD) * 1.8F);
    const float weightS = 6.0F;
    const float weightR = 1.0F + (static_cast<float>(rateR) * 1.8F);
    const float totalWeight = weightA + weightD + weightS + weightR;

    const float x1 = x0 + (totalW * (weightA / totalWeight));
    const float x2 = x1 + (totalW * (weightD / totalWeight));
    const float x3 = x2 + (totalW * (weightS / totalWeight));

    const float susRatio = static_cast<float>(rateS) / 15.0F;
    const float ySus = y0 - ((y0 - yPeak) * susRatio);

    drawList->AddLine(ImVec2(x0, y0), ImVec2(x1, yPeak), curveColor, curveStroke);
    drawList->AddLine(ImVec2(x1, yPeak), ImVec2(x2, ySus), curveColor, curveStroke);
    drawList->AddLine(ImVec2(x2, ySus), ImVec2(x3, ySus), curveColor, curveStroke);
    drawList->AddLine(ImVec2(x3, ySus), ImVec2(x4, y0), curveColor, curveStroke);

    const float curLevel = static_cast<float>(voice.env.level) / 255.0F;
    float curX = x0;
    float curY = y0 - ((y0 - yPeak) * curLevel);

    switch (voice.env.state) {
        case ADSREnvelope::ATTACK:
            curX = x0 + ((x1 - x0) * curLevel);
            curY = y0 - ((y0 - yPeak) * curLevel);
            break;
        case ADSREnvelope::DECAY: {
            const float range = std::max(0.01F, 1.0F - susRatio);
            const float t = std::clamp((1.0F - curLevel) / range, 0.0F, 1.0F);
            curX = x1 + ((x2 - x1) * t);
            curY = yPeak + ((ySus - yPeak) * t);
            break;
        }
        case ADSREnvelope::SUSTAIN:
            curX = (x2 + x3) * 0.5F;
            curY = ySus;
            break;
        case ADSREnvelope::RELEASE: {
            const float range = (susRatio > 0.01F) ? susRatio : 1.0F;
            const float t = std::clamp(1.0F - (curLevel / range), 0.0F, 1.0F);
            curX = x3 + ((x4 - x3) * t);
            curY = ySus + ((y0 - ySus) * t);
            break;
        }
        case ADSREnvelope::IDLE:
        default:
            curX = x0;
            curY = y0;
            break;
    }

    if (voice.env.level > 0 || voice.env.state != ADSREnvelope::IDLE) {
        const ImU32 activeColor = Theme::SidVoiceColors.at(static_cast<size_t>(voiceIndex));

        if (voice.env.state == ADSREnvelope::ATTACK) {
            drawList->AddLine(ImVec2(x0, y0), ImVec2(curX, curY), activeColor, activeStroke);
        } else if (voice.env.state == ADSREnvelope::DECAY) {
            drawList->AddLine(ImVec2(x0, y0), ImVec2(x1, yPeak), activeColor, activeStroke);
            drawList->AddLine(ImVec2(x1, yPeak), ImVec2(curX, curY), activeColor, activeStroke);
        } else if (voice.env.state == ADSREnvelope::SUSTAIN) {
            drawList->AddLine(ImVec2(x0, y0), ImVec2(x1, yPeak), activeColor, activeStroke);
            drawList->AddLine(ImVec2(x1, yPeak), ImVec2(x2, ySus), activeColor, activeStroke);
            drawList->AddLine(ImVec2(x2, ySus), ImVec2(curX, curY), activeColor, activeStroke);
        } else if (voice.env.state == ADSREnvelope::RELEASE) {
            drawList->AddLine(ImVec2(x0, y0), ImVec2(x1, yPeak), activeColor, activeStroke);
            drawList->AddLine(ImVec2(x1, yPeak), ImVec2(x2, ySus), activeColor, activeStroke);
            drawList->AddLine(ImVec2(x2, ySus), ImVec2(x3, ySus), activeColor, activeStroke);
            drawList->AddLine(ImVec2(x3, ySus), ImVec2(curX, curY), activeColor, activeStroke);
        }

        drawList->AddLine(ImVec2(curX, y0), ImVec2(curX, curY), activeColor, cursorStroke);
        drawList->AddCircleFilled(ImVec2(curX, curY), 4.0F * uiScale, Theme::WithAlpha(activeColor, 0x60U));
        drawList->AddCircleFilled(ImVec2(curX, curY), 2.5F * uiScale, activeColor);
    }

    ImGui::Dummy(size);
}

void DrawPianoRoll(const Hardware::SID& sid, float uiScale) {
    const float fullAvailW = ImGui::GetContentRegionAvail().x;
    ImGui::TextUnformatted("Piano Roll:");

    std::array<int, Hardware::SidConstants::kMaxVoices> activeNotes = {-1, -1, -1};
    for (int v = 0; v < static_cast<int>(Hardware::SidConstants::kMaxVoices); ++v) {
        ImGui::SameLine(0.0F, 28.0F * uiScale);
        const auto& voice = sid.GetVoice(v);
        if (voice.frequency > 0 && voice.env.level > 0 && (voice.control & Hardware::SidConstants::kCtrlTest) == 0) {
            if (const auto note = SIDAudioAnalyzer::FrequencyToMidiNote(voice.frequency)) {
                activeNotes.at(static_cast<size_t>(v)) = *note;
            }
        }
        if (activeNotes.at(static_cast<size_t>(v)) >= 0) {
            const float freqHz = SIDAudioAnalyzer::SidFrequencyToHz(voice.frequency);
            std::array<char, 16> noteBuf{};
            const std::string_view noteName = FormatMidiNoteNameToBuf(activeNotes.at(static_cast<size_t>(v)), false, noteBuf);
            ImGui::TextColored(ImColor(Theme::SidVoiceColors.at(static_cast<size_t>(v))).Value,
                               "V%d: %.*s (%.0fHz)", v + 1, static_cast<int>(noteName.size()), noteName.data(), freqHz);
        } else {
            ImGui::TextColored(Theme::TextSecondary, "V%d: ---", v + 1);
        }
    }

    constexpr int START_NOTE = 24;
    constexpr int NUM_WHITE_KEYS = 35;
    const float totalPianoW = fullAvailW;
    const float keyStep = totalPianoW / static_cast<float>(NUM_WHITE_KEYS);
    const float whiteKeyH = 20.0F * uiScale;
    const float blackKeyW = std::max(3.0F * uiScale, std::round(keyStep * 0.58F));
    const float blackKeyH = 12.0F * uiScale;

    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    static constexpr std::array<int, 12> NOTE_TO_WHITE = {
        0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6
    };

    for (int i = 0; i < NUM_WHITE_KEYS; ++i) {
        const float x0 = p0.x + std::round(static_cast<float>(i) * keyStep);
        const float x1 = (i == NUM_WHITE_KEYS - 1) ? (p0.x + totalPianoW)
                                                   : (p0.x + std::round(static_cast<float>(i + 1) * keyStep));
        drawList->AddRectFilled(ImVec2(x0, p0.y), ImVec2(x1, p0.y + whiteKeyH), IM_COL32(230, 230, 230, 255));
        drawList->AddRect(ImVec2(x0, p0.y), ImVec2(x1, p0.y + whiteKeyH), IM_COL32(60, 60, 60, 255));
    }

    for (int oct = 0; oct < 5; ++oct) {
        const int baseW = oct * 7;
        const std::array<int, 5> blackOffsets = {0, 1, 3, 4, 5};
        for (int b : blackOffsets) {
            const float kx = p0.x + std::round((static_cast<float>(baseW + b) * keyStep) + (keyStep * 0.68F));
            const ImVec2 kp0(kx, p0.y);
            const ImVec2 kp1(kx + blackKeyW, p0.y + blackKeyH);
            drawList->AddRectFilled(kp0, kp1, IM_COL32(35, 35, 35, 255));
        }
    }

    for (int v = 0; v < static_cast<int>(Hardware::SidConstants::kMaxVoices); ++v) {
        const int note = activeNotes.at(static_cast<size_t>(v));
        if (note < START_NOTE || note >= (START_NOTE + 60)) {
            continue;
        }
        const int relNote = note - START_NOTE;
        const int oct = relNote / 12;
        const int nInOct = relNote % 12;
        const int whiteIdx = NOTE_TO_WHITE.at(static_cast<size_t>(nInOct));

        if (whiteIdx >= 0) {
            const int keyIdx = (oct * 7) + whiteIdx;
            const float x0 = p0.x + std::round(static_cast<float>(keyIdx) * keyStep);
            const float x1 = (keyIdx == NUM_WHITE_KEYS - 1) ? (p0.x + totalPianoW)
                                                            : (p0.x + std::round(static_cast<float>(keyIdx + 1) * keyStep));
            drawList->AddRectFilled(ImVec2(x0, p0.y + blackKeyH), ImVec2(x1, p0.y + whiteKeyH),
                                    Theme::SidVoiceColors.at(static_cast<size_t>(v)));
        } else {
            const int prevWhite = NOTE_TO_WHITE.at(static_cast<size_t>(nInOct - 1));
            const int keyIdx = (oct * 7) + prevWhite;
            const float kx = p0.x + std::round((static_cast<float>(keyIdx) * keyStep) + (keyStep * 0.68F));
            drawList->AddRectFilled(ImVec2(kx, p0.y), ImVec2(kx + blackKeyW, p0.y + blackKeyH),
                                    Theme::SidVoiceColors.at(static_cast<size_t>(v)));
        }
    }

    ImGui::Dummy(ImVec2(totalPianoW, whiteKeyH));
}

}  // namespace

void SIDOscilloscopeTab::DrawVoiceWaveform(Hardware::SID& sid,
                                          SIDAudioAnalyzer& analyzer,
                                          int voiceIndex,
                                          double sidTime,
                                          bool shouldUpdate,
                                          bool phaseTrigger,
                                          float uiScale) {
    ImGui::BeginGroup();
    ImGui::TextColored(ImColor(Theme::SidVoiceColors.at(static_cast<size_t>(voiceIndex))).Value, "V%d", voiceIndex + 1);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawSIDMuteSoloButtons(sid, voiceIndex, uiScale);

    std::array<float, SIDAudioAnalyzer::WAVE_POINTS> points{};
    analyzer.SynthesizeVoiceWaveform(sid, voiceIndex, sidTime, shouldUpdate, phaseTrigger, points);

    const float minWaveW = 90.0F * uiScale;
    const float waveW = std::clamp(210.0F * uiScale, minWaveW, std::max(minWaveW, ImGui::GetContentRegionAvail().x * 0.25F));
    const float waveH = 30.0F * uiScale;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImColor(Theme::SidVoiceColors.at(static_cast<size_t>(voiceIndex))).Value);
    ImGui::BeginChild(ImGui::GetID(voiceIndex), ImVec2(waveW, waveH), 0, ImGuiWindowFlags_NoInputs);
    ImGui::PlotLines("##Wave", points.data(), static_cast<int>(SIDAudioAnalyzer::WAVE_POINTS),
                     0, nullptr, -1.1F, 1.1F, ImVec2(waveW, waveH));
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    ImGui::EndGroup();
}

void SIDOscilloscopeTab::DrawVoiceADSRWarning(const Hardware::SID& sid, int voiceIndex, bool enabled, float uiScale) {
    const auto& voice = sid.GetVoice(voiceIndex);
    const ImVec2 size(24.0F * uiScale, 26.0F * uiScale);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const uint64_t currentBugClock = voice.GetADSRDelayBugClock();
    if (currentBugClock == 0) {
        lastBugClock_.at(static_cast<size_t>(voiceIndex)) = 0;
        bugAlertTime_.at(static_cast<size_t>(voiceIndex)) = -10.0;
    } else if (currentBugClock != lastBugClock_.at(static_cast<size_t>(voiceIndex))) {
        lastBugClock_.at(static_cast<size_t>(voiceIndex)) = currentBugClock;
        bugAlertTime_.at(static_cast<size_t>(voiceIndex)) = ImGui::GetTime();
    }

    const double now = ImGui::GetTime();
    const bool isWarning = enabled && (now - bugAlertTime_.at(static_cast<size_t>(voiceIndex)) < 2.0);

    if (isWarning) {
        const bool blinkVisible = (static_cast<int>(now * 4.0) % 2 == 0);
        if (blinkVisible) {
            constexpr ImU32 warnColor = IM_COL32(255, 180, 0, 255);
            const char* text = "(!)";
            const ImVec2 textSize = ImGui::CalcTextSize(text);
            const ImVec2 textPos(
                p0.x + ((size.x - textSize.x) * 0.5F),
                p0.y + ((size.y - textSize.y) * 0.5F)
            );
            drawList->AddText(textPos, warnColor, text);
        }

        ImGui::PushID(voiceIndex);
        ImGui::InvisibleButton("##ADSRWarn", size);
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextColored(Theme::Warning, "ADSR Delay Bug / Missing Hard Restart");
            ImGui::Separator();
            ImGui::TextUnformatted("Gate Off -> Gate On occurred in < 2 frames without ADSR = $0000.");
            ImGui::TextUnformatted("The envelope generator may desync or start from an unreleased level,");
            ImGui::TextUnformatted("causing choked notes or missing attack.");
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    } else {
        ImGui::Dummy(size);
    }
}

void SIDOscilloscopeTab::DrawVoiceParameters(const Hardware::SID& sid, int voiceIndex, bool showADSRWarning, float uiScale) {
    const auto& voice = sid.GetVoice(voiceIndex);
    const ImVec4 voiceColor = ImColor(Theme::SidVoiceColors.at(static_cast<size_t>(voiceIndex))).Value;

    ImGui::BeginGroup();
    DrawColoredText(Theme::TextSecondary, "Freq:");
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawColoredText(voiceColor, std::format("{:04X}", voice.frequency));
    ImGui::SameLine(0.0F, 34.0F * uiScale);
    DrawColoredText(Theme::TextSecondary, "PW:");
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    const float dutyPct = (static_cast<float>(voice.pulseWidth & 0x0FFFU) / 4095.0F) * 100.0F;
    DrawColoredText(voiceColor, std::format("{:03X} ({:.0f}%)", voice.pulseWidth, dutyPct));
    ImGui::SameLine(0.0F, 34.0F * uiScale);
    DrawColoredText(Theme::TextSecondary, "Wave:");
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawColoredText(voiceColor, GetSIDWaveformText(voice.control));

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0F * uiScale, 1.0F * uiScale));
    ImGui::AlignTextToFramePadding();
    ImGui::PopStyleVar();

    const EffectiveADSR adsr = ComputeEffectiveADSR(voice);

    DrawColoredText(Theme::TextSecondary, "A:");
    ImGui::SameLine(0.0F, 2.0F * uiScale);
    DrawColoredText(voiceColor, std::format("{:X}", adsr.a));
    ImGui::SameLine(0.0F, 12.0F * uiScale);
    DrawColoredText(Theme::TextSecondary, "D:");
    ImGui::SameLine(0.0F, 2.0F * uiScale);
    DrawColoredText(voiceColor, std::format("{:X}", adsr.d));
    ImGui::SameLine(0.0F, 12.0F * uiScale);
    DrawColoredText(Theme::TextSecondary, "S:");
    ImGui::SameLine(0.0F, 2.0F * uiScale);
    DrawColoredText(voiceColor, std::format("{:X}", adsr.s));
    ImGui::SameLine(0.0F, 12.0F * uiScale);
    DrawColoredText(Theme::TextSecondary, "R:");
    ImGui::SameLine(0.0F, 2.0F * uiScale);
    DrawColoredText(voiceColor, std::format("{:X}", adsr.r));

    ImGui::SameLine(0.0F, 26.0F * uiScale);
    const float pillPadX = 8.0F * uiScale;
    const float pillGap = 10.0F * uiScale;
    const float pillsW = ImGui::CalcTextSize("GATE").x + ImGui::CalcTextSize("SYNC").x +
                         ImGui::CalcTextSize("RING").x + ImGui::CalcTextSize("TEST").x +
                         (pillPadX * 8.0F) + (pillGap * 3.0F);
    const float warnW = 24.0F * uiScale;
    const float warnGapsW = 8.0F * uiScale;
    const float adsrW = std::clamp(ImGui::GetContentRegionAvail().x - pillsW - warnW - warnGapsW,
                                   70.0F * uiScale, 320.0F * uiScale);
    DrawVoiceADSR(voice, voiceIndex, adsrW, 26.0F * uiScale, uiScale);

    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawVoiceADSRWarning(sid, voiceIndex, showADSRWarning, uiScale);
    ImGui::SameLine(0.0F, 4.0F * uiScale);

    DrawSIDStatusPill("GATE", (voice.control & Hardware::SidConstants::kCtrlGate) != 0, false, pillPadX, uiScale);
    ImGui::SameLine(0.0F, pillGap);
    DrawSIDStatusPill("SYNC", (voice.control & Hardware::SidConstants::kCtrlSync) != 0, false, pillPadX, uiScale);
    ImGui::SameLine(0.0F, pillGap);
    DrawSIDStatusPill("RING", (voice.control & Hardware::SidConstants::kCtrlRing) != 0, false, pillPadX, uiScale);
    ImGui::SameLine(0.0F, pillGap);
    DrawSIDStatusPill("TEST", (voice.control & Hardware::SidConstants::kCtrlTest) != 0, false, pillPadX, uiScale);
    ImGui::EndGroup();
}

void SIDOscilloscopeTab::Draw(Hardware::SID& sid,
                              SIDAudioAnalyzer& analyzer,
                              double sidTime,
                              bool shouldUpdate,
                              bool phaseTrigger,
                              bool showADSRWarning,
                              const std::array<float, SIDAudioAnalyzer::NUM_BANDS>& spectrum,
                              const std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS>& voiceShares,
                              float uiScale) {
    for (int voiceIndex = 0; voiceIndex < static_cast<int>(Hardware::SidConstants::kMaxVoices); ++voiceIndex) {
        ImGui::PushID(voiceIndex);
        if (voiceIndex > 0) {
            ImGui::Separator();
        }

        DrawVoiceWaveform(sid, analyzer, voiceIndex, sidTime, shouldUpdate, phaseTrigger, uiScale);
        ImGui::SameLine(0.0F, 28.0F * uiScale);
        DrawVoiceParameters(sid, voiceIndex, showADSRWarning, uiScale);

        ImGui::PopID();
    }

    ImGui::Separator();
    DrawPianoRoll(sid, uiScale);
    ImGui::Spacing();
    const SpectrumBarStyle compactStyle{
        .barHeight = 14.0F * uiScale,
        .verticalPad = std::max(1.0F, 1.0F * uiScale),
        .minBarHeight = 1.5F * uiScale,
        .minPeakHeight = 1.0F * uiScale,
        .peakLineThickness = std::max(1.0F, 1.0F * uiScale),
        .peakLineAlpha = 200,
        .drawBorder = false,
        .dummyExtraHeight = 0.0F,
    };
    DrawSIDSpectrumBars(spectrum, voiceShares, compactPeakHold_, compactPeakTimers_, compactStyle, uiScale);
}

}  // namespace GUI
