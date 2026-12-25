#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <mutex>
#include <string>
#include <vector>

#include "Hardware/Core/AnsiVt100Parser.h"
#include "Hardware/Core/Console.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/TerminalBuffer.h"

namespace Console {

class TerminalSession final : public Hardware::ISerializable {
   public:
    TerminalSession() = default;
    ~TerminalSession() override = default;
    TerminalSession(const TerminalSession&) = delete;
    TerminalSession& operator=(const TerminalSession&) = delete;
    TerminalSession(TerminalSession&&) = delete;
    TerminalSession& operator=(TerminalSession&&) = delete;

    [[nodiscard]] std::vector<std::string> GetLines() const;
    [[nodiscard]] std::string GetCurrentLine() const;

    [[nodiscard]] const Cell& GetCell(int col, int row) const;
    [[nodiscard]] int GetCursorX() const noexcept;
    [[nodiscard]] int GetCursorY() const noexcept;
    [[nodiscard]] bool IsCursorVisible() const noexcept;
    [[nodiscard]] size_t GetScrollbackCount() const noexcept;
    [[nodiscard]] const std::string& GetScrollbackLine(size_t index) const noexcept;
    [[nodiscard]] bool IsAlternateScreen() const noexcept;
    [[nodiscard]] uint32_t GetDefaultFg() const noexcept;
    [[nodiscard]] uint32_t GetDefaultBg() const noexcept;
    [[nodiscard]] uint64_t GetVersion() const noexcept;
    [[nodiscard]] std::mutex& GetMutex() const noexcept;
    void CaptureRenderSnapshot(RenderSnapshot& outSnapshot) const;

    void Clear();
    void OutputCallback(char character);
    void SetInputResponseCallback(std::function<void(char)> callback);

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inputStream) override;

   private:
    TerminalBuffer buffer;
    AnsiVt100Parser parser;
    mutable std::mutex sessionMutex;
};

}  // namespace Console
