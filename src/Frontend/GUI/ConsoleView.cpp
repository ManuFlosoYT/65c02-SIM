#include "Frontend/GUI/ConsoleView.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <string_view>

#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/GUI/TerminalInputMapper.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Console.h"

namespace GUI {

namespace {

void InjectSequence(Control::AppState& state, std::string_view seq) {
    if (!state.backend) {
        return;
    }
    for (char chr : seq) {
        state.backend->InjectKey(chr);
    }
}

void HandleQueueCharacters(Control::AppState& state, const ImGuiIO& imgui_io) {
    if (!state.backend) {
        return;
    }
    for (int idx = 0; idx < imgui_io.InputQueueCharacters.Size; idx++) {
        unsigned int chr = imgui_io.InputQueueCharacters[idx];
        if (chr == '\r' || chr == '\n') {
            continue;
        }
        std::array<char, 5> utf8Buf = {0};
        size_t len = TerminalInputMapper::CodepointToUtf8(chr, utf8Buf);
        for (size_t i = 0; i < len; ++i) {
            state.backend->InjectKey(utf8Buf[i]);
        }
    }
}

void HandleNavigationKeys(Control::AppState& state, const ImGuiIO& imgui_io) {
    static constexpr std::array<ImGuiKey, 11> navKeys = {
        ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_RightArrow, ImGuiKey_LeftArrow,
        ImGuiKey_Home, ImGuiKey_End, ImGuiKey_Insert, ImGuiKey_Delete,
        ImGuiKey_PageUp, ImGuiKey_PageDown, ImGuiKey_Tab
    };

    std::string seq;
    for (ImGuiKey key : navKeys) {
        if (ImGui::IsKeyPressed(key)) {
            if (TerminalInputMapper::MapNavigationKey(key, imgui_io.KeyShift, imgui_io.KeyCtrl, imgui_io.KeyAlt, seq)) {
                InjectSequence(state, seq);
            }
        }
    }
}

void HandleSpecialKeys(Control::AppState& state, const ImGuiIO& imgui_io) {
    if (!state.backend) {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        state.backend->InjectKey(0x1B);
    }
    if (!imgui_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Tab)) {
        state.backend->InjectKey(0x09);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
        state.backend->InjectKey(0x7F);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
        state.backend->InjectKey('\r');
    }
}

void HandleCtrlKeys(Control::AppState& state, const ImGuiIO& imgui_io) {
    if (imgui_io.KeyCtrl) {
        std::string seq;
        for (int key = ImGuiKey_A; key <= ImGuiKey_Z; key++) {
            if (key == ImGuiKey_V) {
                continue;
            }
            auto imguiKey = static_cast<ImGuiKey>(key);
            if (ImGui::IsKeyPressed(imguiKey)) {
                if (TerminalInputMapper::MapCtrlKey(imguiKey, seq)) {
                    InjectSequence(state, seq);
                }
            }
        }
    }
}

bool HandlePasteInput(Control::AppState& state, const ImGuiIO& imgui_io) {
    bool isPaste = (imgui_io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V)) ||
                   (imgui_io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_V)) ||
                   (imgui_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Insert));
    if (isPaste) {
        PasteClipboardToBackend(state);
        return true;
    }
    return false;
}

}  // namespace

void PasteClipboardToBackend(Control::AppState& state) {
    const char* clip = ImGui::GetClipboardText();
    if (clip != nullptr && clip[0] != '\0' && state.backend) {
        state.backend->InjectText(clip);
    }
}

void HandleConsoleInput(Control::AppState& state) {
    if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
        ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) &&
        (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
        ImGui::SetWindowFocus("Console");
    }

    const ImGuiIO& imgui_io = ImGui::GetIO();
    if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && !imgui_io.WantTextInput &&
        ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        Frontend::Platform::StartTextInput();

        if (HandlePasteInput(state, imgui_io)) {
            return;
        }

        HandleQueueCharacters(state, imgui_io);
        HandleNavigationKeys(state, imgui_io);
        HandleSpecialKeys(state, imgui_io);
        HandleCtrlKeys(state, imgui_io);
    }
}

void DrawConsoleView(Control::AppState& state, ConsoleViewState& viewState) {
    HandleConsoleInput(state);

    ::Console::CaptureRenderSnapshot(viewState.snapshot);
    const auto& snapshot = viewState.snapshot;

    ImFont* font = ImGui::GetFont();
    float fontSize = ImGui::GetFontSize();
    float charWidth = ImGui::CalcTextSize("A").x;
    float charHeight = ImGui::GetTextLineHeight();

    size_t scrollbackCount = snapshot.isAltScreen ? 0 : snapshot.scrollbackLines.size();
    float totalWidth = charWidth * static_cast<float>(::Console::TERMINAL_COLS);
    float totalHeight = charHeight * static_cast<float>(scrollbackCount + ::Console::TERMINAL_ROWS);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::DeepBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(6.0F * state.render.uiScale, 6.0F * state.render.uiScale));
    ImGui::BeginChild("TerminalRegion", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize(std::max(totalWidth, ImGui::GetContentRegionAvail().x),
                      std::max(totalHeight, ImGui::GetContentRegionAvail().y));
    ImGui::InvisibleButton("##TerminalCanvas", canvasSize);
    if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
        (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right))) {
        ImGui::SetWindowFocus("Console");
        if (Frontend::Platform::IsTouchDevice()) {
            Frontend::Platform::ShowSoftKeyboard();
        }
    }

    for (size_t i = 0; i < scrollbackCount; ++i) {
        const std::string& line = snapshot.scrollbackLines[i];
        if (!line.empty()) {
            ImVec2 linePos(origin.x, origin.y + static_cast<float>(i) * charHeight);
            drawList->AddText(font, fontSize, linePos, ::Console::DEFAULT_FG, line.c_str());
        }
    }

    float gridYOffset = static_cast<float>(scrollbackCount) * charHeight;

    for (int row = 0; row < ::Console::TERMINAL_ROWS; ++row) {
        const size_t rowBase = static_cast<size_t>(row) * ::Console::TERMINAL_COLS;
        float rowY = origin.y + gridYOffset + static_cast<float>(row) * charHeight;
        int col = 0;
        while (col < ::Console::TERMINAL_COLS) {
            const auto& firstCell = snapshot.screen[rowBase + static_cast<size_t>(col)];
            uint32_t bg = firstCell.bg;
            if ((firstCell.attributes & ::Console::ATTR_INVERSE) != 0) {
                bg = firstCell.fg;
            }

            int runEnd = col + 1;
            while (runEnd < ::Console::TERMINAL_COLS) {
                const auto& nextCell = snapshot.screen[rowBase + static_cast<size_t>(runEnd)];
                uint32_t nextBg = nextCell.bg;
                if ((nextCell.attributes & ::Console::ATTR_INVERSE) != 0) {
                    nextBg = nextCell.fg;
                }
                if (nextBg != bg) {
                    break;
                }
                runEnd++;
            }

            if ((bg & 0xFF000000) != 0) {
                ImVec2 rectMin(origin.x + static_cast<float>(col) * charWidth, rowY);
                ImVec2 rectMax(origin.x + static_cast<float>(runEnd) * charWidth, rowY + charHeight);
                drawList->AddRectFilled(rectMin, rectMax, bg);
            }

            col = runEnd;
        }

        for (col = 0; col < ::Console::TERMINAL_COLS; ++col) {
            const auto& cell = snapshot.screen[rowBase + static_cast<size_t>(col)];
            if (cell.codepoint > 32) {
                uint32_t fg = cell.fg;
                if ((cell.attributes & ::Console::ATTR_INVERSE) != 0) {
                    fg = cell.bg;
                    if ((fg & 0xFF000000) == 0) {
                        fg = 0xFF000000;
                    }
                }

                std::array<char, 5> utf8Buf = {0};
                TerminalInputMapper::CodepointToUtf8(cell.codepoint, utf8Buf);

                ImVec2 textPos(origin.x + static_cast<float>(col) * charWidth, rowY);
                drawList->AddText(font, fontSize, textPos, fg, utf8Buf.data());

                if ((cell.attributes & ::Console::ATTR_UNDERLINE) != 0) {
                    drawList->AddLine(ImVec2(textPos.x, textPos.y + charHeight - 1.0F),
                                      ImVec2(textPos.x + charWidth, textPos.y + charHeight - 1.0F), fg);
                }
            }
        }
    }

    bool isEmuActive =
        state.backend && state.backend->IsRunning() && !state.backend->IsPaused() && !state.backend->IsHalted();
    if (snapshot.cursorVisible && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        bool showCursor = !isEmuActive || (static_cast<int>(ImGui::GetTime() * 2.0) % 2 == 0);
        if (showCursor) {
            int cx = snapshot.cursorX;
            int cy = snapshot.cursorY;
            if (cx >= 0 && cx < ::Console::TERMINAL_COLS && cy >= 0 && cy < ::Console::TERMINAL_ROWS) {
                float curY = origin.y + gridYOffset + static_cast<float>(cy) * charHeight;
                ImVec2 cMin(origin.x + static_cast<float>(cx) * charWidth, curY);
                ImVec2 cMax(origin.x + static_cast<float>(cx + 1) * charWidth, curY + charHeight);
                drawList->AddRect(cMin, cMax, ::Console::DEFAULT_FG);
            }
        }
    }

    float currentScrollY = ImGui::GetScrollY();
    float currentMaxY = ImGui::GetScrollMaxY();

    if (scrollbackCount == 0) {
        viewState.autoScroll = true;
    } else {
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) && ImGui::GetIO().MouseWheel > 0.0F) {
            viewState.autoScroll = false;
        } else if (viewState.lastScrollY >= 0.0F && currentScrollY < viewState.lastScrollY &&
                   currentScrollY < currentMaxY - 10.0F) {
            viewState.autoScroll = false;
        }
        if (currentScrollY >= currentMaxY - 10.0F) {
            viewState.autoScroll = true;
        }
    }
    viewState.lastScrollY = currentScrollY;

    if (!snapshot.isAltScreen && viewState.autoScroll) {
        ImGui::SetScrollHereY(1.0F);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

}  // namespace GUI
