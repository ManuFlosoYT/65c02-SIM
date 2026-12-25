#include "Hardware/Core/TerminalBuffer.h"

#include <algorithm>
#include <cstring>

#include "Hardware/Core/ISerializable.h"

namespace Console {

namespace {
constexpr size_t kSerializedCellSize = 13;
constexpr size_t kSerializedRowBytes = static_cast<size_t>(TERMINAL_COLS) * kSerializedCellSize;
}  // namespace

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back('?');
    }
}

TerminalBuffer::TerminalBuffer() {
    ResetBuffer();
}

void TerminalBuffer::ResetBuffer() {
    const Cell blank{.codepoint = ' ', .fg = defaultFg, .bg = defaultBg, .attributes = 0};
    screen.fill(blank);
    altScreen.fill(blank);
    screenTopRow = 0;
    altTopRow = 0;
    useAltScreen = false;
    for (size_t i = 0; i < scrollbackCount; ++i) {
        scrollbackLines[(scrollbackHead + i) % CONSOLE_MAX_LINES].clear();
    }
    scrollbackHead = 0;
    scrollbackCount = 0;
    cursorX = 0;
    cursorY = 0;
    savedCursorX = 0;
    savedCursorY = 0;
    altSavedCursorX = 0;
    altSavedCursorY = 0;
    cursorVisible = true;
    currentFg = defaultFg;
    currentBg = defaultBg;
    currentAttrs = 0;
    version++;
    scrollbackVersion++;
}

std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& TerminalBuffer::ActiveScreen() noexcept {
    return useAltScreen ? altScreen : screen;
}

const std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& TerminalBuffer::ActiveScreen() const noexcept {
    return useAltScreen ? altScreen : screen;
}

const std::string& TerminalBuffer::GetScrollbackLine(size_t index) const noexcept {
    static const std::string emptyLine;
    if (index >= scrollbackCount) {
        return emptyLine;
    }
    return scrollbackLines[(scrollbackHead + index) % CONSOLE_MAX_LINES];
}

void TerminalBuffer::CopyActiveScreenLogical(std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& out) const noexcept {
    const auto& grid = ActiveScreen();
    const size_t top = ActiveTopRow();
    const size_t firstRows = static_cast<size_t>(TERMINAL_ROWS) - top;
    const size_t firstCells = firstRows * TERMINAL_COLS;
    std::copy_n(grid.data() + top * TERMINAL_COLS, firstCells, out.data());
    if (top > 0) {
        std::copy_n(grid.data(), top * TERMINAL_COLS, out.data() + firstCells);
    }
}

void TerminalBuffer::ScrollUp() {
    auto& grid = ActiveScreen();
    uint8_t& top = useAltScreen ? altTopRow : screenTopRow;
    if (!useAltScreen) {
        std::string& dst = (scrollbackCount < CONSOLE_MAX_LINES)
                               ? scrollbackLines[(scrollbackHead + scrollbackCount) % CONSOLE_MAX_LINES]
                               : scrollbackLines[scrollbackHead];
        dst.clear();
        if (dst.capacity() < TERMINAL_COLS) {
            dst.reserve(TERMINAL_COLS);
        }
        const size_t topOffset = static_cast<size_t>(top) * TERMINAL_COLS;
        for (int col = 0; col < TERMINAL_COLS; ++col) {
            AppendUtf8(dst, grid[topOffset + static_cast<size_t>(col)].codepoint);
        }
        while (!dst.empty() && dst.back() == ' ') {
            dst.pop_back();
        }
        if (scrollbackCount < CONSOLE_MAX_LINES) {
            scrollbackCount++;
        } else {
            scrollbackHead = (scrollbackHead + 1) % CONSOLE_MAX_LINES;
        }
        scrollbackVersion++;
    }
    top = static_cast<uint8_t>((top + 1) % TERMINAL_ROWS);
    const size_t bottomOffset = PhysicalRow(TERMINAL_ROWS - 1, top) * TERMINAL_COLS;
    std::fill_n(grid.data() + bottomOffset, TERMINAL_COLS, Cell{' ', currentFg, currentBg, 0});
}

void TerminalBuffer::PutChar(uint32_t codepoint) {
    if (cursorX >= TERMINAL_COLS) {
        cursorX = 0;
        cursorY++;
        if (cursorY >= TERMINAL_ROWS) {
            ScrollUp();
            cursorY = TERMINAL_ROWS - 1;
        }
    }
    CellAt(cursorX, cursorY) = Cell{codepoint, currentFg, currentBg, currentAttrs};
    cursorX++;
}

void TerminalBuffer::ClearDisplay(int mode) {
    auto& grid = ActiveScreen();
    const uint8_t top = ActiveTopRow();
    const Cell blank{' ', currentFg, currentBg, 0};
    if (mode == 2 || mode == 3) {
        grid.fill(blank);
    } else if (mode == 0) {
        const size_t curRowOff = PhysicalRow(cursorY, top) * TERMINAL_COLS;
        for (int col = cursorX; col < TERMINAL_COLS; ++col) {
            grid[curRowOff + static_cast<size_t>(col)] = blank;
        }
        for (int row = cursorY + 1; row < TERMINAL_ROWS; ++row) {
            std::fill_n(grid.data() + PhysicalRow(row, top) * TERMINAL_COLS, TERMINAL_COLS, blank);
        }
    } else if (mode == 1) {
        for (int row = 0; row < cursorY; ++row) {
            std::fill_n(grid.data() + PhysicalRow(row, top) * TERMINAL_COLS, TERMINAL_COLS, blank);
        }
        const size_t curRowOff = PhysicalRow(cursorY, top) * TERMINAL_COLS;
        for (int col = 0; col <= cursorX && col < TERMINAL_COLS; ++col) {
            grid[curRowOff + static_cast<size_t>(col)] = blank;
        }
    }
}

void TerminalBuffer::ClearLine(int mode) {
    auto& grid = ActiveScreen();
    const size_t curRowOff = PhysicalRow(cursorY, ActiveTopRow()) * TERMINAL_COLS;
    const Cell blank{' ', currentFg, currentBg, 0};
    if (mode == 2) {
        std::fill_n(grid.data() + curRowOff, TERMINAL_COLS, blank);
    } else if (mode == 0) {
        for (int col = cursorX; col < TERMINAL_COLS; ++col) {
            grid[curRowOff + static_cast<size_t>(col)] = blank;
        }
    } else if (mode == 1) {
        for (int col = 0; col <= cursorX && col < TERMINAL_COLS; ++col) {
            grid[curRowOff + static_cast<size_t>(col)] = blank;
        }
    }
}

std::vector<std::string> TerminalBuffer::GetLinesUnlocked() const {
    std::vector<std::string> result;
    result.reserve(scrollbackCount + TERMINAL_ROWS);
    for (size_t i = 0; i < scrollbackCount; ++i) {
        result.push_back(GetScrollbackLine(i));
    }
    const auto& grid = ActiveScreen();
    const uint8_t top = ActiveTopRow();
    for (int row = 0; row < TERMINAL_ROWS; ++row) {
        std::string line;
        line.reserve(TERMINAL_COLS);
        const size_t rowOff = PhysicalRow(row, top) * TERMINAL_COLS;
        for (int col = 0; col < TERMINAL_COLS; ++col) {
            AppendUtf8(line, grid[rowOff + static_cast<size_t>(col)].codepoint);
        }
        while (!line.empty() && line.back() == ' ') {
            line.pop_back();
        }
        if (!line.empty() || row < cursorY) {
            result.push_back(std::move(line));
        }
    }
    return result;
}

std::string TerminalBuffer::GetCurrentLineUnlocked() const {
    std::string result;
    if (cursorY >= 0 && cursorY < TERMINAL_ROWS) {
        const auto& grid = ActiveScreen();
        const size_t rowOff = PhysicalRow(cursorY, ActiveTopRow()) * TERMINAL_COLS;
        for (int col = 0; col <= cursorX && col < TERMINAL_COLS; ++col) {
            AppendUtf8(result, grid[rowOff + static_cast<size_t>(col)].codepoint);
        }
    }
    return result;
}

bool TerminalBuffer::SaveState(std::ostream& out) const {
    Hardware::ISerializable::Serialize(out, useAltScreen);
    Hardware::ISerializable::Serialize(out, cursorX);
    Hardware::ISerializable::Serialize(out, cursorY);
    Hardware::ISerializable::Serialize(out, cursorVisible);
    Hardware::ISerializable::Serialize(out, currentFg);
    Hardware::ISerializable::Serialize(out, currentBg);
    Hardware::ISerializable::Serialize(out, currentAttrs);
    Hardware::ISerializable::Serialize(out, defaultFg);
    Hardware::ISerializable::Serialize(out, defaultBg);

    auto count = static_cast<uint32_t>(scrollbackCount);
    Hardware::ISerializable::Serialize(out, count);
    for (size_t i = 0; i < scrollbackCount; ++i) {
        Hardware::ISerializable::Serialize(out, GetScrollbackLine(i));
    }

    std::array<char, kSerializedRowBytes> rowBuf{};
    auto serializeGrid = [&out, &rowBuf](const std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& grid, uint8_t topRow) {
        for (int r = 0; r < TERMINAL_ROWS; ++r) {
            char* dst = rowBuf.data();
            const size_t rowOff = PhysicalRow(r, topRow) * TERMINAL_COLS;
            for (int c = 0; c < TERMINAL_COLS; ++c) {
                const Cell& cell = grid[rowOff + static_cast<size_t>(c)];
                std::memcpy(dst, &cell.codepoint, sizeof(cell.codepoint));
                std::memcpy(dst + 4, &cell.fg, sizeof(cell.fg));
                std::memcpy(dst + 8, &cell.bg, sizeof(cell.bg));
                dst[12] = static_cast<char>(cell.attributes);
                dst += kSerializedCellSize;
            }
            out.write(rowBuf.data(), static_cast<std::streamsize>(rowBuf.size()));
        }
    };

    serializeGrid(screen, screenTopRow);
    serializeGrid(altScreen, altTopRow);

    return out.good();
}

bool TerminalBuffer::LoadState(std::istream& inputStream) {
    ResetBuffer();

    Hardware::ISerializable::Deserialize(inputStream, useAltScreen);
    Hardware::ISerializable::Deserialize(inputStream, cursorX);
    Hardware::ISerializable::Deserialize(inputStream, cursorY);
    Hardware::ISerializable::Deserialize(inputStream, cursorVisible);
    Hardware::ISerializable::Deserialize(inputStream, currentFg);
    Hardware::ISerializable::Deserialize(inputStream, currentBg);
    Hardware::ISerializable::Deserialize(inputStream, currentAttrs);
    Hardware::ISerializable::Deserialize(inputStream, defaultFg);
    Hardware::ISerializable::Deserialize(inputStream, defaultBg);
    if (!inputStream.good()) {
        return false;
    }

    cursorX = std::clamp(cursorX, 0, TERMINAL_COLS);
    cursorY = std::clamp(cursorY, 0, TERMINAL_ROWS - 1);

    uint32_t count = 0;
    Hardware::ISerializable::Deserialize(inputStream, count);
    if (!inputStream.good() || count > CONSOLE_MAX_LINES) {
        return false;
    }
    scrollbackHead = 0;
    scrollbackCount = count;
    for (uint32_t i = 0; i < count; ++i) {
        Hardware::ISerializable::Deserialize(inputStream, scrollbackLines[i]);
        if (!inputStream.good()) {
            return false;
        }
    }

    std::array<char, kSerializedRowBytes> rowBuf{};
    auto deserializeGrid = [&inputStream, &rowBuf](std::array<Cell, TERMINAL_ROWS * TERMINAL_COLS>& grid) -> bool {
        for (int r = 0; r < TERMINAL_ROWS; ++r) {
            inputStream.read(rowBuf.data(), static_cast<std::streamsize>(rowBuf.size()));
            if (!inputStream.good()) {
                return false;
            }
            const char* src = rowBuf.data();
            const size_t rowOff = static_cast<size_t>(r) * TERMINAL_COLS;
            for (int c = 0; c < TERMINAL_COLS; ++c) {
                Cell& cell = grid[rowOff + static_cast<size_t>(c)];
                std::memcpy(&cell.codepoint, src, sizeof(cell.codepoint));
                std::memcpy(&cell.fg, src + 4, sizeof(cell.fg));
                std::memcpy(&cell.bg, src + 8, sizeof(cell.bg));
                cell.attributes = static_cast<uint8_t>(src[12]);
                src += kSerializedCellSize;
            }
        }
        return true;
    };

    if (!deserializeGrid(screen) || !deserializeGrid(altScreen)) {
        return false;
    }

    screenTopRow = 0;
    altTopRow = 0;
    version++;
    scrollbackVersion++;

    return inputStream.good();
}

}  // namespace Console
