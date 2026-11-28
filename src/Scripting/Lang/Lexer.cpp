#include "Lexer.h"
#include <charconv>

namespace System::Hardware::Scripting::Lang {

TokenType Lexer::getKeywordType(std::string_view text) {
    switch (text.size()) {
        case 2:
            if (text == "if") return TokenType::If;
            break;
        case 3:
            if (text == "let") return TokenType::Let;
            break;
        case 4:
            if (text == "else") return TokenType::Else;
            if (text == "true") return TokenType::True;
            break;
        case 5:
            if (text == "while") return TokenType::While;
            if (text == "break") return TokenType::Break;
            if (text == "false") return TokenType::False;
            if (text == "print") return TokenType::Print;
            break;
        case 7:
            if (text == "changed") return TokenType::Changed;
            break;
        case 8:
            if (text == "continue") return TokenType::Continue;
            break;
        default:
            break;
    }
    return TokenType::Identifier;
}

Lexer::Lexer(std::string_view source) : source(source) {}

std::vector<Token> Lexer::scanTokens() {
    tokens.clear();
    tokens.reserve(source.size() / 4 + 4);
    start = 0;
    current = 0;
    line = 1;
    columnStart = 1;
    columnCurrent = 1;

    while (!isAtEnd()) {
        skipWhitespace();
        if (isAtEnd()) {
            break;
        }

        start = current;
        columnStart = columnCurrent;
        scanToken();
    }

    tokens.emplace_back(TokenType::Eof, "", line, columnCurrent);
    return std::move(tokens);
}

void Lexer::scanToken() {
    char c = advance();
    switch (c) {
        case '(': tokens.push_back(makeToken(TokenType::LeftParen)); break;
        case ')': tokens.push_back(makeToken(TokenType::RightParen)); break;
        case '{': tokens.push_back(makeToken(TokenType::LeftBrace)); break;
        case '}': tokens.push_back(makeToken(TokenType::RightBrace)); break;
        case '[': tokens.push_back(makeToken(TokenType::LeftBracket)); break;
        case ']': tokens.push_back(makeToken(TokenType::RightBracket)); break;
        case ',': tokens.push_back(makeToken(TokenType::Comma)); break;
        case '.': tokens.push_back(makeToken(TokenType::Dot)); break;
        case '-': tokens.push_back(makeToken(TokenType::Minus)); break;
        case '+': tokens.push_back(makeToken(TokenType::Plus)); break;
        case ';': tokens.push_back(makeToken(TokenType::Semicolon)); break;
        case '*': tokens.push_back(makeToken(TokenType::Star)); break;
        case '!':
            tokens.push_back(makeToken(match('=') ? TokenType::BangEqual : TokenType::Bang));
            break;
        case '=':
            tokens.push_back(makeToken(match('=') ? TokenType::EqualEqual : TokenType::Equal));
            break;
        case '<':
            tokens.push_back(makeToken(match('=') ? TokenType::LessEqual : TokenType::Less));
            break;
        case '>':
            tokens.push_back(makeToken(match('=') ? TokenType::GreaterEqual : TokenType::Greater));
            break;
        case '/':
            if (match('/')) {
                while (peek() != '\n' && !isAtEnd()) {
                    advance();
                }
            } else {
                tokens.push_back(makeToken(TokenType::Slash));
            }
            break;
        case '"': stringToken(); break;
        case '$': hexDollarToken(); break;
        case '&':
            tokens.push_back(match('&') ? makeToken(TokenType::AndAnd) : errorToken("Unexpected character."));
            break;
        case '|':
            tokens.push_back(match('|') ? makeToken(TokenType::OrOr) : errorToken("Unexpected character."));
            break;
        default:
            if (isDigit(c)) {
                numberToken();
            } else if (isAlpha(c)) {
                identifierToken();
            } else {
                tokens.push_back(errorToken("Unexpected character."));
            }
            break;
    }
}

void Lexer::skipWhitespace() {
    for (;;) {
        char c = peek();
        switch (c) {
            case ' ':
            case '\r':
            case '\t':
                advance();
                break;
            case '\n':
                line++;
                advance();
                columnCurrent = 1;
                break;
            default:
                return;
        }
    }
}

char Lexer::advance() {
    current++;
    columnCurrent++;
    return source[current - 1];
}

bool Lexer::match(char expected) {
    if (isAtEnd()) {
        return false;
    }
    if (source[current] != expected) {
        return false;
    }

    current++;
    columnCurrent++;
    return true;
}

char Lexer::peek() const {
    if (isAtEnd()) {
        return '\0';
    }
    return source[current];
}

bool Lexer::isAtEnd() const {
    return current >= source.length();
}

void Lexer::stringToken() {
    while (peek() != '"' && !isAtEnd()) {
        if (peek() == '\n') {
            line++;
            columnCurrent = 1;
        }
        advance();
    }

    if (isAtEnd()) {
        tokens.push_back(errorToken("Unterminated string."));
        return;
    }

    advance();

    std::string_view value = source.substr(start + 1, current - start - 2);
    tokens.push_back(makeToken(TokenType::String, value));
}

void Lexer::numberToken() {
    int base = 10;
    
    if (source[start] == '0' && (peek() == 'x' || peek() == 'X')) {
        advance();
        base = 16;
        while (isDigit(peek()) || (peek() >= 'a' && peek() <= 'f') || (peek() >= 'A' && peek() <= 'F')) {
            advance();
        }
    } else {
        while (isDigit(peek())) {
            advance();
        }
    }

    std::string_view numView = source.substr(start, current - start);
    int64_t val = 0;
    std::string_view literalView = (base == 16) ? numView.substr(2) : numView;
    
    if (!ParseIntegerLiteral(literalView, base, val)) {
        tokens.push_back(errorToken(base == 16 ? "Invalid hex number format." : "Invalid decimal number format."));
        return;
    }

    tokens.emplace_back(TokenType::Number, std::string(numView), line, columnStart, val);
}

void Lexer::hexDollarToken() {
    while (isDigit(peek()) || (peek() >= 'a' && peek() <= 'f') || (peek() >= 'A' && peek() <= 'F')) {
        advance();
    }
    std::string_view numView = source.substr(start, current - start);
    if (numView.size() <= 1) {
        tokens.push_back(errorToken("Expect hex digits after '$'."));
        return;
    }
    int64_t val = 0;
    if (!ParseIntegerLiteral(numView.substr(1), 16, val)) {
        tokens.push_back(errorToken("Invalid hex number format."));
        return;
    }
    tokens.emplace_back(TokenType::Number, std::string(numView), line, columnStart, val);
}

void Lexer::identifierToken() {
    while (isAlphaNumeric(peek())) {
        advance();
    }

    std::string_view text = source.substr(start, current - start);
    tokens.push_back(makeToken(getKeywordType(text), text));
}

bool Lexer::isAlpha(char c) {
    return (c >= 'a' && c <= 'z') ||
           (c >= 'A' && c <= 'Z') ||
            c == '_';
}

bool Lexer::isDigit(char c) {
    return c >= '0' && c <= '9';
}

bool Lexer::isAlphaNumeric(char c) {
    return isAlpha(c) || isDigit(c);
}

Token Lexer::makeToken(TokenType type) const {
    return {type, std::string(source.substr(start, current - start)), line, columnStart};
}

Token Lexer::makeToken(TokenType type, std::string_view text) const {
    return {type, std::string(text), line, columnStart};
}

Token Lexer::errorToken(std::string_view message) const {
    return {TokenType::Error, std::string(message), line, columnStart};
}

} // namespace System::Hardware::Scripting::Lang
