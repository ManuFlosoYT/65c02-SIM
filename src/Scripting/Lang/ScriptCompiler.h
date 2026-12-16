#pragma once

#include "AST.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace System::Hardware::Scripting::Lang {

class ScriptCompiler {
public:
    [[nodiscard]] static std::vector<std::unique_ptr<Stmt>> compileProgram(std::string_view source);
    [[nodiscard]] static std::unique_ptr<Expr> compileExpression(std::string_view source);
    [[nodiscard]] static bool validateExpression(std::string_view source, std::string* outError = nullptr);
};

} // namespace System::Hardware::Scripting::Lang
