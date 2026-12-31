#include "Frontend/GUI/LCDWindow.h"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cfloat>

#include "Frontend/GUI/Style/Style.h"

namespace GUI {

void DrawLCDWindow(const Hardware::LCD::LCDSnapshot& snapshot, float uiScale, const WindowSlot& slot) {
    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0F * uiScale, 10.0F * uiScale));
    ImGui::Begin("LCD Output", nullptr, slot.flags);

    ImU32 cellColor = snapshot.initialized ? Theme::LcdCellInactive : Theme::LcdPetroleumBg;
    ImU32 textColor = Theme::LcdActivePixel;

    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    ImVec2 cursorPos = ImGui::GetCursorScreenPos();

    float avail_w = ImGui::GetContentRegionAvail().x;
    float avail_h = ImGui::GetContentRegionAvail().y;

    draw_list->AddRectFilled(cursorPos, ImVec2(cursorPos.x + avail_w, cursorPos.y + avail_h), Theme::LcdPetroleumBg);
    draw_list->AddRect(cursorPos, ImVec2(cursorPos.x + avail_w, cursorPos.y + avail_h), Theme::LcdBevelBorder);

    float cell_w = avail_w / 16.0F;
    float cell_h = avail_h / 2.0F;
    const float padding = std::max(1.0F, 2.0F * uiScale);
    const float cursorInset = std::max(1.0F, 2.0F * uiScale);
    const float boldOffset = std::max(0.5F, 1.0F * uiScale);

    ImFont* font = ImGui::GetFont();
    const float maxByHeight = cell_h * 0.8F;
    const ImVec2 refSize = font->CalcTextSizeA(maxByHeight, FLT_MAX, 0.0F, "W");
    const float maxCellTextW = std::max(1.0F, (cell_w - (padding * 2.0F)) * 0.88F);
    const float maxByWidth = (refSize.x > 0.0F) ? (maxByHeight * (maxCellTextW / refSize.x)) : maxByHeight;
    const float fontSize = std::max(4.0F, std::min(maxByHeight, maxByWidth));

    for (int row = 0; row < 2; ++row) {
        for (int col = 0; col < 16; ++col) {
            float charX = cursorPos.x + (static_cast<float>(col) * cell_w);
            float charY = cursorPos.y + (static_cast<float>(row) * cell_h);

            ImVec2 cell_min = ImVec2(charX + padding, charY + padding);
            ImVec2 cell_max = ImVec2(charX + cell_w - padding, charY + cell_h - padding);

            draw_list->AddRectFilled(cell_min, cell_max, cellColor);

            if (snapshot.displayOn) {
                char charChar = snapshot.screen[static_cast<size_t>(row)][static_cast<size_t>(col)];
                if (charChar != 0) {
                    std::array<char, 2> str = {charChar, 0};

                    ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0F, str.data());
                    float textX = charX + ((cell_w - textSize.x) * 0.5F);
                    float textY = charY + ((cell_h - textSize.y) * 0.5F);

                    draw_list->AddText(font, fontSize, ImVec2(textX + boldOffset, textY), textColor, str.data());
                    draw_list->AddText(font, fontSize, ImVec2(textX, textY), textColor, str.data());
                }

                if (snapshot.cursorOn && row == snapshot.cursorY && col == snapshot.cursorX) {
                    ImVec2 cursor_min = ImVec2(cell_min.x + cursorInset, cell_max.y - (cell_h * 0.15F));
                    ImVec2 cursor_max = ImVec2(cell_max.x - cursorInset, cell_max.y - cursorInset);
                    draw_list->AddRectFilled(cursor_min, cursor_max, textColor);
                }
            }
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

}  // namespace GUI
