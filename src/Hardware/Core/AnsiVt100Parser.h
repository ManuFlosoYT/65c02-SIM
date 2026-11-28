#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace Console {

struct TerminalBuffer;

enum class ParserState : uint8_t { Ground, Escape, Csi, CharsetG0, CharsetG1, Osc };

class AnsiVt100Parser {
   public:
    AnsiVt100Parser() = default;

    void Reset();
    void ProcessChar(char character, TerminalBuffer& buffer, std::string* outResponse = nullptr);
    void SetResponseCallback(std::function<void(char)> callback);
    [[nodiscard]] const std::function<void(char)>& GetResponseCallback() const noexcept { return responseCallback; }

   private:
    std::function<void(char)> responseCallback;
    std::array<int, 16> csiParams{};
    std::array<char, 128> oscBuffer{};
    int currentParam = 0;
    uint32_t utf8Codepoint = 0;
    int utf8Remaining = 0;
    uint8_t csiParamCount = 0;
    uint8_t oscLength = 0;
    ParserState parserState = ParserState::Ground;
    bool hasCurrentParam = false;
    bool isPrivateMode = false;
    bool decSpecialGraphics = false;

    void ExecuteOsc(TerminalBuffer& buffer);
    void HandleSGR(TerminalBuffer& buffer);
    void ExecuteCsi(char cmd, TerminalBuffer& buffer, std::string* outResponse);
};

}  // namespace Console
