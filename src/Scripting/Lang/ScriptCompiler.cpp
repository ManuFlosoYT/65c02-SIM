#include "ScriptCompiler.h"
#include "Lexer.h"
#include "Parser.h"
#include <exception>

namespace System::Hardware::Scripting::Lang {

namespace {

std::vector<Token> scanTokensChecked(std::string_view source) {
    Lexer lexer(source);
    auto tokens = lexer.scanTokens();
    for (const auto& token : tokens) {
        if (token.type == TokenType::Error) {
            throw ParseError(token, token.lexeme);
        }
    }
    return tokens;
}

} // namespace

std::vector<std::unique_ptr<Stmt>> ScriptCompiler::compileProgram(std::string_view source) {
    const auto tokens = scanTokensChecked(source);
    Parser parser(tokens);
    return parser.parse();
}

std::unique_ptr<Expr> ScriptCompiler::compileExpression(std::string_view source) {
    if (source.empty()) {
        return nullptr;
    }
    const auto tokens = scanTokensChecked(source);
    Parser parser(tokens);
    return parser.parseExpression();
}

bool ScriptCompiler::validateExpression(std::string_view source, std::string* outError) {
    if (source.empty()) {
        if (outError != nullptr) {
            *outError = "Expression is empty";
        }
        return false;
    }

    try {
        const auto tokens = scanTokensChecked(source);
        Parser parser(tokens);
        if (parser.parseExpression() == nullptr) {
            if (outError != nullptr) {
                *outError = "Failed to parse expression";
            }
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (outError != nullptr) {
            *outError = e.what();
        }
        return false;
    } catch (...) {
        if (outError != nullptr) {
            *outError = "Unknown parse error";
        }
        return false;
    }
}

} // namespace System::Hardware::Scripting::Lang
