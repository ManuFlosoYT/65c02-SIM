#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

namespace Console {

constexpr int TERMINAL_COLS = 80;
constexpr int TERMINAL_ROWS = 25;
constexpr size_t CONSOLE_MAX_LINES = 1000;

constexpr uint8_t ATTR_BOLD = 1 << 0;
constexpr uint8_t ATTR_UNDERLINE = 1 << 1;
constexpr uint8_t ATTR_INVERSE = 1 << 2;

constexpr uint32_t DEFAULT_FG = 0xFFCCCCCC;
constexpr uint32_t DEFAULT_BG = 0x00000000;

struct Cell {
    uint32_t codepoint = ' ';
    uint32_t fg = DEFAULT_FG;
    uint32_t bg = DEFAULT_BG;
    uint8_t attributes = 0;
};

struct RenderSnapshot {
    std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS> screen{};
    std::vector<std::string> scrollbackLines;
    uint64_t version = 0;
    uint64_t scrollbackVersion = 0;
    int cursorX = 0;
    int cursorY = 0;
    uint32_t defaultFg = DEFAULT_FG;
    uint32_t defaultBg = DEFAULT_BG;
    bool isAltScreen = false;
    bool cursorVisible = true;
};

class TerminalSession;

[[nodiscard]] TerminalSession& DefaultSession();

[[nodiscard]] std::vector<std::string> GetLines();
[[nodiscard]] std::string GetCurrentLine();

[[nodiscard]] const Cell& GetCell(int col, int row);
[[nodiscard]] int GetCursorX();
[[nodiscard]] int GetCursorY();
[[nodiscard]] bool IsCursorVisible();
[[nodiscard]] size_t GetScrollbackCount();
[[nodiscard]] const std::string& GetScrollbackLine(size_t index);
[[nodiscard]] bool IsAlternateScreen();
[[nodiscard]] uint32_t GetDefaultFg();
[[nodiscard]] uint32_t GetDefaultBg();
[[nodiscard]] std::mutex& GetMutex();
void CaptureRenderSnapshot(RenderSnapshot& outSnapshot);

void Clear();
void OutputCallback(char character);
void SetInputResponseCallback(std::function<void(char)> callback);

bool SaveState(std::ostream& out);
bool LoadState(std::istream& inputStream);

}  // namespace Console
