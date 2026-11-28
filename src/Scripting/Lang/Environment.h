#pragma once

#include "Value.h"
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace System::Hardware::Scripting::Lang {

class Environment {
public:
    Environment() = default;
    explicit Environment(std::shared_ptr<Environment> enclosing);
    explicit Environment(Environment* enclosing);

    void reset(Environment* newEnclosing);
    void define(std::string_view name, Value value);
    Value get(const Token& name);
    void assign(const Token& name, const Value& value);

private:
    std::shared_ptr<Environment> enclosingShared;
    Environment* enclosing = nullptr;
    std::vector<std::pair<std::string, Value>> values;
};

} // namespace System::Hardware::Scripting::Lang
