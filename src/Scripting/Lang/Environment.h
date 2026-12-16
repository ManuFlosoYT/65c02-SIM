#pragma once

#include "Value.h"
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace System::Hardware::Scripting::Lang {

class Environment {
public:
    Environment() = default;
    explicit Environment(Environment* enclosing) noexcept;

    void reset(Environment* newEnclosing) noexcept;
    void define(std::string_view name, Value value);
    [[nodiscard]] Value get(const Token& name) const;
    void assign(const Token& name, const Value& value);

private:
    Environment* enclosing = nullptr;
    std::vector<std::pair<std::string, Value>> values;
};

} // namespace System::Hardware::Scripting::Lang
