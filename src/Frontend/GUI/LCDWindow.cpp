#include "Frontend/GUI/LCDWindow.h"

#include <imgui.h>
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
    float padding = 2.0F;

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

                    ImFont* font = ImGui::GetFont();
                    float fontSize = cell_h * 0.8F;

                    ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0F, str.data());
                    float textX = charX + ((cell_w - textSize.x) * 0.5F);
                    float textY = charY + ((cell_h - textSize.y) * 0.5F);

                    // Simulate pseudo-bold by double-rendering with 1px offset
                    draw_list->AddText(font, fontSize, ImVec2(textX + 1.0F, textY), textColor, str.data());
                    draw_list->AddText(font, fontSize, ImVec2(textX, textY), textColor, str.data());
                }

                if (snapshot.cursorOn && row == snapshot.cursorY && col == snapshot.cursorX) {
                    ImVec2 cursor_min = ImVec2(cell_min.x + 2.0F, cell_max.y - (cell_h * 0.15F));
                    ImVec2 cursor_max = ImVec2(cell_max.x - 2.0F, cell_max.y - 2.0F);
                    draw_list->AddRectFilled(cursor_min, cursor_max, textColor);
                }
            }
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

}  // namespace GUI
