#include "Hardware/Core/Console.h"

#include <utility>

#include "Hardware/Core/TerminalSession.h"

namespace Console {

TerminalSession& DefaultSession() {
    static TerminalSession instance;
    return instance;
}

std::mutex& GetMutex() { return DefaultSession().GetMutex(); }

const Cell& GetCell(int col, int row) { return DefaultSession().GetCell(col, row); }

int GetCursorX() { return DefaultSession().GetCursorX(); }
int GetCursorY() { return DefaultSession().GetCursorY(); }
bool IsCursorVisible() { return DefaultSession().IsCursorVisible(); }
size_t GetScrollbackCount() { return DefaultSession().GetScrollbackCount(); }

const std::string& GetScrollbackLine(size_t index) { return DefaultSession().GetScrollbackLine(index); }

bool IsAlternateScreen() { return DefaultSession().IsAlternateScreen(); }
uint32_t GetDefaultFg() { return DefaultSession().GetDefaultFg(); }
uint32_t GetDefaultBg() { return DefaultSession().GetDefaultBg(); }

void CaptureRenderSnapshot(RenderSnapshot& outSnapshot) { DefaultSession().CaptureRenderSnapshot(outSnapshot); }

void SetInputResponseCallback(std::function<void(char)> callback) {
    DefaultSession().SetInputResponseCallback(std::move(callback));
}

std::vector<std::string> GetLines() { return DefaultSession().GetLines(); }

std::string GetCurrentLine() { return DefaultSession().GetCurrentLine(); }

void Clear() { DefaultSession().Clear(); }

void OutputCallback(char character) { DefaultSession().OutputCallback(character); }

bool SaveState(std::ostream& out) { return DefaultSession().SaveState(out); }

bool LoadState(std::istream& inputStream) { return DefaultSession().LoadState(inputStream); }

}  // namespace Console
