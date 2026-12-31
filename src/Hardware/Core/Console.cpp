#include "Hardware/Core/Console.h"

#include <utility>

#include "Hardware/Core/TerminalSession.h"

namespace Console {

TerminalSession& DefaultSession() {
    static TerminalSession instance;
    return instance;
}

const Cell& GetCell(int col, int row) { return DefaultSession().GetCell(col, row); }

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

}  // namespace Console
