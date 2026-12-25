#pragma once

#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "Hardware/Core/Console.h"

namespace Console {

struct TerminalBuffer {
    std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS> screen{};
    std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS> altScreen{};
    std::array<std::string, CONSOLE_MAX_LINES> scrollbackLines{};

    uint64_t version = 1;
    uint64_t scrollbackVersion = 1;
    size_t scrollbackHead = 0;
    size_t scrollbackCount = 0;

    int cursorX = 0;
    int cursorY = 0;
    int savedCursorX = 0;
    int savedCursorY = 0;
    int altSavedCursorX = 0;
    int altSavedCursorY = 0;

    uint32_t currentFg = DEFAULT_FG;
    uint32_t currentBg = DEFAULT_BG;
    uint32_t defaultFg = DEFAULT_FG;
    uint32_t defaultBg = DEFAULT_BG;
    uint32_t savedFg = DEFAULT_FG;
    uint32_t savedBg = DEFAULT_BG;

    uint8_t screenTopRow = 0;
    uint8_t altTopRow = 0;
    uint8_t currentAttrs = 0;
    uint8_t savedAttrs = 0;
    bool useAltScreen = false;
    bool cursorVisible = true;

    TerminalBuffer();

    void ResetBuffer();
    [[nodiscard]] std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& ActiveScreen() noexcept;
    [[nodiscard]] const std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& ActiveScreen() const noexcept;
    [[nodiscard]] uint8_t ActiveTopRow() const noexcept { return useAltScreen ? altTopRow : screenTopRow; }
    [[nodiscard]] static size_t PhysicalRow(int logicalRow, uint8_t topRow) noexcept {
        return (static_cast<size_t>(topRow) + static_cast<size_t>(logicalRow)) % TERMINAL_ROWS;
    }
    [[nodiscard]] Cell& CellAt(int col, int row) noexcept {
        return ActiveScreen()[PhysicalRow(row, ActiveTopRow()) * TERMINAL_COLS + static_cast<size_t>(col)];
    }
    [[nodiscard]] const Cell& CellAt(int col, int row) const noexcept {
        return ActiveScreen()[PhysicalRow(row, ActiveTopRow()) * TERMINAL_COLS + static_cast<size_t>(col)];
    }
    [[nodiscard]] size_t GetScrollbackCount() const noexcept { return scrollbackCount; }
    [[nodiscard]] const std::string& GetScrollbackLine(size_t index) const noexcept;
    void CopyActiveScreenLogical(std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& out) const noexcept;

    void ScrollUp();
    void PutChar(uint32_t codepoint);
    void ClearDisplay(int mode);
    void ClearLine(int mode);

    [[nodiscard]] std::vector<std::string> GetLinesUnlocked() const;
    [[nodiscard]] std::string GetCurrentLineUnlocked() const;

    bool SaveState(std::ostream& out) const;
    bool LoadState(std::istream& inputStream);
};

void AppendUtf8(std::string& out, uint32_t cp);

}  // namespace Console
