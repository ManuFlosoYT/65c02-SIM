#pragma once

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

#include "Frontend/GUI/Style/Style.h"
#include "Hardware/Audio/SID.h"

namespace GUI {

inline void DrawColoredText(const ImVec4& color, std::string_view text) {
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopStyleColor();
}

inline void ShowHoveredTooltip(std::string_view text, ImGuiHoveredFlags flags = ImGuiHoveredFlags_None) {
    if (ImGui::IsItemHovered(flags)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
        ImGui::EndTooltip();
    }
}

[[nodiscard]] inline float CalcButtonWidth(const char* label, float padMultiplier = 2.0F) {
    return ImGui::CalcTextSize(label).x + (ImGui::GetStyle().FramePadding.x * padMultiplier);
}

struct WrappingRow {
    float availWidth = ImGui::GetContentRegionAvail().x;
    float spacingX = ImGui::GetStyle().ItemSpacing.x;
    float currentX = 0.0F;

    void PlaceNext(float itemWidth) {
        if (currentX > 0.0F && (currentX + spacingX + itemWidth) <= availWidth) {
            ImGui::SameLine();
            currentX += spacingX + itemWidth;
            return;
        }
        currentX = itemWidth;
    }
};

[[nodiscard]] inline ImVec2 ClampSizeToViewport(ImVec2 desired, ImVec2 workSize, float maxFraction = 0.95F) noexcept {
    const float maxW = std::max(1.0F, workSize.x * maxFraction);
    const float maxH = std::max(1.0F, workSize.y * maxFraction);
    return {std::min(desired.x, maxW), std::min(desired.y, maxH)};
}

inline void ClosePopupModalIfOpen(const char* popupId) {
    if (ImGui::IsPopupOpen(popupId)) {
        if (ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
}

inline void DrawCopyableField(const char* label, const std::string& value, const char* copyIdSuffix,
                              float inputWidth) {
    static std::string lastCopiedId;
    static double lastCopiedTime = -10.0;

    ImGui::TextUnformatted(label);
    std::array<char, 512> buf{};
    const size_t len = std::min(value.size(), buf.size() - 1U);
    if (len > 0U) {
        std::memcpy(buf.data(), value.data(), len);
    }

    const std::string inputId = std::string("##input") + copyIdSuffix;
    ImGui::SetNextItemWidth(inputWidth);
    ImGui::InputText(inputId.c_str(), buf.data(), buf.size(), ImGuiInputTextFlags_ReadOnly);
    ImGui::SameLine();

    const bool justCopied = (lastCopiedId == copyIdSuffix) && ((ImGui::GetTime() - lastCopiedTime) < 1.5);
    const char* copyLabel = justCopied ? "Copied!" : "Copy";
    const std::string btnId = std::string(copyLabel) + "##copy" + copyIdSuffix;
    if (justCopied) {
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::Success);
    }
    if (ImGui::Button(btnId.c_str(), ImVec2(CalcButtonWidth("Copied!", 4.0F), 0.0F))) {
        ImGui::SetClipboardText(value.c_str());
        lastCopiedId = copyIdSuffix;
        lastCopiedTime = ImGui::GetTime();
    }
    if (justCopied) {
        ImGui::PopStyleColor();
    }
}

inline void DrawMuteSoloButtons(const char* idSuffix, bool isMuted, bool isSolo, bool& muteClicked, bool& soloClicked,
                                bool richStyle = true) {
    const std::string muteLabel = std::string("M##") + idSuffix;
    const std::string soloLabel = std::string("S##") + idSuffix;

    int muteColorCount = 0;
    if (isMuted) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::MuteActive);
        ++muteColorCount;
        if (richStyle) {
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95F, 0.30F, 0.30F, 1.0F));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.70F, 0.15F, 0.15F, 1.0F));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 1.0F, 1.0F, 1.0F));
            muteColorCount += 3;
        }
    }
    muteClicked = ImGui::SmallButton(muteLabel.c_str());
    if (muteColorCount > 0) {
        ImGui::PopStyleColor(muteColorCount);
    }

    ImGui::SameLine(0.0F, 4.0F);

    int soloColorCount = 0;
    if (isSolo) {
        ImGui::PushStyleColor(ImGuiCol_Button, Theme::SoloActive);
        ++soloColorCount;
        if (richStyle) {
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0F, 0.80F, 0.20F, 1.0F));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.75F, 0.55F, 0.05F, 1.0F));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.0F, 0.0F, 0.0F, 1.0F));
            soloColorCount += 3;
        }
    }
    soloClicked = ImGui::SmallButton(soloLabel.c_str());
    if (soloColorCount > 0) {
        ImGui::PopStyleColor(soloColorCount);
    }
}

[[nodiscard]] inline bool DrawSidModelCombo(const char* id, Hardware::SIDModel& model, bool shortLabels = false) {
    static constexpr std::array<const char*, 2> kFullLabels = {"MOS 6581", "MOS 8580"};
    static constexpr std::array<const char*, 2> kShortLabels = {"6581", "8580"};
    const auto& labels = shortLabels ? kShortLabels : kFullLabels;
    int currentIdx = (model == Hardware::SIDModel::MOS8580) ? 1 : 0;
    if (ImGui::Combo(id, &currentIdx, labels.data(), static_cast<int>(labels.size()))) {
        model = (currentIdx == 1) ? Hardware::SIDModel::MOS8580 : Hardware::SIDModel::MOS6581;
        return true;
    }
    return false;
}

[[nodiscard]] inline std::string_view FormatFrequencyHz(double hz, std::span<char> buf) noexcept {
    int written = 0;
    if (hz >= 1000000.0) {
        written = std::snprintf(buf.data(), buf.size(), "%.2f MHz", hz / 1000000.0);
    } else if (hz >= 1000.0) {
        written = std::snprintf(buf.data(), buf.size(), "%.2f kHz", hz / 1000.0);
    } else {
        written = std::snprintf(buf.data(), buf.size(), "%.0f Hz", hz);
    }
    if (written <= 0) {
        return {};
    }
    return {buf.data(), std::min(static_cast<size_t>(written), buf.size() - 1U)};
}

[[nodiscard]] inline std::string_view FormatMidiNoteNameToBuf(int midiNote, bool padNaturalWithDash,
                                                              std::span<char> buf) noexcept {
    static constexpr std::array<const char*, 12> kNames = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
    };
    static constexpr std::array<const char*, 12> kPaddedNames = {
        "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-",
    };
    const int noteInOctave = ((midiNote % 12) + 12) % 12;
    const int octave = (midiNote / 12) - 1;
    const char* name = padNaturalWithDash ? kPaddedNames[static_cast<size_t>(noteInOctave)]
                                          : kNames[static_cast<size_t>(noteInOctave)];
    const int written = std::snprintf(buf.data(), buf.size(), "%s%d", name, octave);
    if (written <= 0) {
        return {};
    }
    return {buf.data(), std::min(static_cast<size_t>(written), buf.size() - 1U)};
}

[[nodiscard]] inline std::string FormatMidiNoteName(int midiNote, bool padNaturalWithDash = false) {
    std::array<char, 16> buf{};
    return std::string(FormatMidiNoteNameToBuf(midiNote, padNaturalWithDash, buf));
}

}  // namespace GUI
