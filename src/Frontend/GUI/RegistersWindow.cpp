#include "Frontend/GUI/RegistersWindow.h"

#include <imgui.h>
#include <format>
#include <string>

#include "Frontend/GUI/Style/Style.h"
#include "Hardware/CPU/CPU.h"

namespace GUI {

namespace {

void DrawFlagBadge(const char* label, bool active) {
    constexpr ImVec2 badgeSize(20.0F, 20.0F);
    constexpr float rounding = 4.0F;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 p1 = ImVec2(p0.x + badgeSize.x, p0.y + badgeSize.y);

    ImU32 bgCol = active ? ImGui::GetColorU32(Theme::AccentActive) : ImGui::GetColorU32(Theme::Surface);
    ImU32 textCol = active ? Theme::LcdPetroleumBg : ImGui::GetColorU32(Theme::TextSecondary);

    drawList->AddRectFilled(p0, p1, bgCol, rounding);
    if (!active) {
        drawList->AddRect(p0, p1, ImGui::GetColorU32(Theme::BorderSubtle), rounding);
    }

    ImVec2 textSize = ImGui::CalcTextSize(label);
    ImVec2 textPos(p0.x + ((badgeSize.x - textSize.x) * 0.5F), p0.y + ((badgeSize.y - textSize.y) * 0.5F));
    drawList->AddText(textPos, textCol, label);

    ImGui::Dummy(badgeSize);
}

}  // namespace

void DrawRegistersSection(const Hardware::CPU* cpu, float uiScale) {
    const Hardware::CPU defaultCpu{};
    const bool disabled = (cpu == nullptr);
    if (disabled) {
        ImGui::BeginDisabled(true);
    }
    const Hardware::CPU& regs = cpu != nullptr ? *cpu : defaultCpu;

    auto printHex16 = [](const char* prefix, uint16_t val) {
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
        ImGui::TextUnformatted(prefix);
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0F, 0.0F);
        std::string valStr = std::format("{:04X}", val);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentPrimary);
        ImGui::TextUnformatted(valStr.c_str());
        ImGui::PopStyleColor();
    };
    auto printHex8 = [](const char* prefix, uint8_t val) {
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
        ImGui::TextUnformatted(prefix);
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0F, 0.0F);
        std::string valStr = std::format("{:02X}", static_cast<int>(val));
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentPrimary);
        ImGui::TextUnformatted(valStr.c_str());
        ImGui::PopStyleColor();
    };

    printHex16("PC: ", regs.PC);
    ImGui::SameLine(0.0F, 16.0F * uiScale);
    printHex16("SP: ", regs.SP);
    ImGui::SameLine(0.0F, 16.0F * uiScale);
    printHex8("A:  ", regs.A);
    ImGui::SameLine(0.0F, 16.0F * uiScale);
    printHex8("X:  ", regs.X);
    ImGui::SameLine(0.0F, 16.0F * uiScale);
    printHex8("Y:  ", regs.Y);
    ImGui::SameLine(0.0F, 16.0F * uiScale);

    ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextSecondary);
    ImGui::TextUnformatted("Flags:");
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0F, 8.0F * uiScale);
    ImGui::BeginGroup();
    DrawFlagBadge("N", regs.N != 0);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawFlagBadge("V", regs.V != 0);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawFlagBadge("B", regs.B != 0);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawFlagBadge("D", regs.D != 0);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawFlagBadge("I", regs.I != 0);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawFlagBadge("Z", regs.Z != 0);
    ImGui::SameLine(0.0F, 4.0F * uiScale);
    DrawFlagBadge("C", regs.C != 0);
    ImGui::EndGroup();
    if (ImGui::BeginItemTooltip()) {
        std::string valStr = std::format("0x{:02X}", static_cast<int>(regs.GetStatus()));
        ImGui::TextUnformatted(valStr.c_str());
        ImGui::EndTooltip();
    }
    if (disabled) {
        ImGui::EndDisabled();
    }
}

}  // namespace GUI
