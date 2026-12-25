#include "Hardware/Core/TerminalSession.h"

#include <utility>

namespace Console {

std::mutex& TerminalSession::GetMutex() const noexcept { return sessionMutex; }

const Cell& TerminalSession::GetCell(int col, int row) const {
    static const Cell emptyCell{' ', DEFAULT_FG, DEFAULT_BG, 0};
    if (row < 0 || row >= TERMINAL_ROWS || col < 0 || col >= TERMINAL_COLS) {
        return emptyCell;
    }
    return buffer.CellAt(col, row);
}

int TerminalSession::GetCursorX() const noexcept { return buffer.cursorX; }
int TerminalSession::GetCursorY() const noexcept { return buffer.cursorY; }
bool TerminalSession::IsCursorVisible() const noexcept { return buffer.cursorVisible; }
size_t TerminalSession::GetScrollbackCount() const noexcept { return buffer.GetScrollbackCount(); }

const std::string& TerminalSession::GetScrollbackLine(size_t index) const noexcept {
    return buffer.GetScrollbackLine(index);
}

bool TerminalSession::IsAlternateScreen() const noexcept { return buffer.useAltScreen; }
uint32_t TerminalSession::GetDefaultFg() const noexcept { return buffer.defaultFg; }
uint32_t TerminalSession::GetDefaultBg() const noexcept { return buffer.defaultBg; }
uint64_t TerminalSession::GetVersion() const noexcept { return buffer.version; }

void TerminalSession::CaptureRenderSnapshot(RenderSnapshot& outSnapshot) const {
    std::lock_guard<std::mutex> lock(sessionMutex);
    if (outSnapshot.version == buffer.version && outSnapshot.version != 0) {
        return;
    }
    const bool scrollbackDirty =
        outSnapshot.scrollbackVersion != buffer.scrollbackVersion || outSnapshot.isAltScreen != buffer.useAltScreen;
    outSnapshot.version = buffer.version;
    outSnapshot.cursorX = buffer.cursorX;
    outSnapshot.cursorY = buffer.cursorY;
    outSnapshot.defaultFg = buffer.defaultFg;
    outSnapshot.defaultBg = buffer.defaultBg;
    outSnapshot.isAltScreen = buffer.useAltScreen;
    outSnapshot.cursorVisible = buffer.cursorVisible;
    buffer.CopyActiveScreenLogical(outSnapshot.screen);
    if (scrollbackDirty) {
        outSnapshot.scrollbackVersion = buffer.scrollbackVersion;
        if (!buffer.useAltScreen) {
            const size_t count = buffer.GetScrollbackCount();
            outSnapshot.scrollbackLines.resize(count);
            for (size_t i = 0; i < count; ++i) {
                outSnapshot.scrollbackLines[i] = buffer.GetScrollbackLine(i);
            }
        } else {
            outSnapshot.scrollbackLines.clear();
        }
    }
}

void TerminalSession::SetInputResponseCallback(std::function<void(char)> callback) {
    std::lock_guard<std::mutex> lock(sessionMutex);
    parser.SetResponseCallback(std::move(callback));
}

std::vector<std::string> TerminalSession::GetLines() const {
    std::lock_guard<std::mutex> lock(sessionMutex);
    return buffer.GetLinesUnlocked();
}

std::string TerminalSession::GetCurrentLine() const {
    std::lock_guard<std::mutex> lock(sessionMutex);
    return buffer.GetCurrentLineUnlocked();
}

void TerminalSession::Clear() {
    std::lock_guard<std::mutex> lock(sessionMutex);
    buffer.ResetBuffer();
    parser.Reset();
}

void TerminalSession::OutputCallback(char character) {
    std::string pendingResponse;
    std::function<void(char)> callbackCopy;
    {
        std::lock_guard<std::mutex> lock(sessionMutex);
        parser.ProcessChar(character, buffer, &pendingResponse);
        buffer.version++;
        if (!pendingResponse.empty()) {
            callbackCopy = parser.GetResponseCallback();
        }
    }
    if (callbackCopy) {
        for (char ch : pendingResponse) {
            callbackCopy(ch);
        }
    }
}

bool TerminalSession::SaveState(std::ostream& out) const {
    std::lock_guard<std::mutex> lock(sessionMutex);
    return buffer.SaveState(out);
}

bool TerminalSession::LoadState(std::istream& inputStream) {
    std::lock_guard<std::mutex> lock(sessionMutex);
    parser.Reset();
    return buffer.LoadState(inputStream);
}

}  // namespace Console
