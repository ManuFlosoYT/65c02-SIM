#pragma once

#include "Token.h"
#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace System::Hardware::Scripting::Lang {

static inline bool ParseIntegerLiteral(std::string_view str, int base, int64_t& outVal) {
    if (str.empty()) {
        return false;
    }
    auto result = std::from_chars(str.data(), str.data() + str.size(), outVal, base);
    return result.ec == std::errc{} && result.ptr == (str.data() + str.size());
}

class Lexer {
public:
    explicit Lexer(std::string_view source);

    static inline bool ParseIntegerLiteral(std::string_view str, int base, int64_t& outVal) {
        return Lang::ParseIntegerLiteral(str, base, outVal);
    }

    std::vector<Token> scanTokens();

private:
    void scanToken();
    char advance();
    [[nodiscard]] char peek() const;
    [[nodiscard]] bool isAtEnd() const;
    bool match(char expected);

    void skipWhitespace();

    void stringToken();
    void numberToken();
    void hexDollarToken();
    void identifierToken();

    static bool isAlpha(char c);
    static bool isDigit(char c);
    static bool isAlphaNumeric(char c);

    [[nodiscard]] Token makeToken(TokenType type) const;
    [[nodiscard]] Token makeToken(TokenType type, std::string_view text) const;
    [[nodiscard]] Token errorToken(std::string_view message) const;

    std::string_view source;
    size_t start = 0;
    size_t current = 0;
    int line = 1;
    int columnStart = 1;
    int columnCurrent = 1;

    std::vector<Token> tokens;

    static TokenType getKeywordType(std::string_view text);
};

} // namespace System::Hardware::Scripting::Lang
