#include "Hardware/Core/Console.h"

#include <mutex>

#include "Hardware/Core/AnsiVt100Parser.h"
#include "Hardware/Core/TerminalBuffer.h"

namespace Console {

struct ConsoleContext {
    TerminalBuffer buffer;
    AnsiVt100Parser parser;
};

static ConsoleContext& GetContext() {
    static ConsoleContext instance;
    return instance;
}

std::mutex& GetMutex() {
    static std::mutex s_consoleMutex;
    return s_consoleMutex;
}

const Cell& GetCell(int col, int row) {
    static const Cell emptyCell{' ', DEFAULT_FG, DEFAULT_BG, 0};
    auto& ctx = GetContext();
    if (row < 0 || row >= TERMINAL_ROWS || col < 0 || col >= TERMINAL_COLS) {
        return emptyCell;
    }
    return ctx.buffer.CellAt(col, row);
}

int GetCursorX() { return GetContext().buffer.cursorX; }
int GetCursorY() { return GetContext().buffer.cursorY; }
bool IsCursorVisible() { return GetContext().buffer.cursorVisible; }
size_t GetScrollbackCount() { return GetContext().buffer.GetScrollbackCount(); }

const std::string& GetScrollbackLine(size_t index) {
    return GetContext().buffer.GetScrollbackLine(index);
}

bool IsAlternateScreen() { return GetContext().buffer.useAltScreen; }
uint32_t GetDefaultFg() { return GetContext().buffer.defaultFg; }
uint32_t GetDefaultBg() { return GetContext().buffer.defaultBg; }

void CaptureRenderSnapshot(RenderSnapshot& outSnapshot) {
    std::lock_guard<std::mutex> lock(GetMutex());
    const auto& buf = GetContext().buffer;
    if (outSnapshot.version == buf.version && outSnapshot.version != 0) {
        return;
    }
    outSnapshot.version = buf.version;
    outSnapshot.cursorX = buf.cursorX;
    outSnapshot.cursorY = buf.cursorY;
    outSnapshot.defaultFg = buf.defaultFg;
    outSnapshot.defaultBg = buf.defaultBg;
    outSnapshot.isAltScreen = buf.useAltScreen;
    outSnapshot.cursorVisible = buf.cursorVisible;
    buf.CopyActiveScreenLogical(outSnapshot.screen);
    if (!buf.useAltScreen) {
        const size_t count = buf.GetScrollbackCount();
        outSnapshot.scrollbackLines.resize(count);
        for (size_t i = 0; i < count; ++i) {
            outSnapshot.scrollbackLines[i] = buf.GetScrollbackLine(i);
        }
    } else {
        outSnapshot.scrollbackLines.clear();
    }
}

void SetInputResponseCallback(std::function<void(char)> callback) {
    std::lock_guard<std::mutex> lock(GetMutex());
    GetContext().parser.SetResponseCallback(std::move(callback));
}

std::vector<std::string> GetLines() {
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetContext().buffer.GetLinesUnlocked();
}

std::string GetCurrentLine() {
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetContext().buffer.GetCurrentLineUnlocked();
}

void Clear() {
    std::lock_guard<std::mutex> lock(GetMutex());
    GetContext().buffer.ResetBuffer();
    GetContext().parser.Reset();
}

void OutputCallback(char character) {
    std::string pendingResponse;
    std::function<void(char)> callbackCopy;
    {
        std::lock_guard<std::mutex> lock(GetMutex());
        auto& ctx = GetContext();
        ctx.parser.ProcessChar(character, ctx.buffer, &pendingResponse);
        ctx.buffer.version++;
        if (!pendingResponse.empty()) {
            callbackCopy = ctx.parser.GetResponseCallback();
        }
    }
    if (callbackCopy) {
        for (char ch : pendingResponse) {
            callbackCopy(ch);
        }
    }
}

bool SaveState(std::ostream& out) {
    std::lock_guard<std::mutex> lock(GetMutex());
    return GetContext().buffer.SaveState(out);
}

bool LoadState(std::istream& inputStream) {
    std::lock_guard<std::mutex> lock(GetMutex());
    auto& ctx = GetContext();
    ctx.parser.Reset();
    return ctx.buffer.LoadState(inputStream);
}

}  // namespace Console
