#include "Environment.h"

namespace System::Hardware::Scripting::Lang {

Environment::Environment(std::shared_ptr<Environment> enclosing)
    : enclosingShared(std::move(enclosing)), enclosing(enclosingShared.get()) {}

Environment::Environment(Environment* enclosing) : enclosing(enclosing) {}

void Environment::reset(Environment* newEnclosing) {
    enclosingShared.reset();
    enclosing = newEnclosing;
    values.clear();
}

void Environment::define(std::string_view name, Value value) {
    for (auto& [k, v] : values) {
        if (k == name) {
            v = std::move(value);
            return;
        }
    }
    values.emplace_back(std::string(name), std::move(value));
}

Value Environment::get(const Token& name) {
    for (const auto& [k, v] : values) {
        if (k == name.lexeme) {
            return v;
        }
    }

    if (enclosing != nullptr) {
        return enclosing->get(name);
    }

    throw RuntimeError(name, "Undefined variable '" + name.lexeme + "'.");
}

void Environment::assign(const Token& name, const Value& value) {
    for (auto& [k, v] : values) {
        if (k == name.lexeme) {
            v = value;
            return;
        }
    }

    if (enclosing != nullptr) {
        enclosing->assign(name, value);
        return;
    }

    throw RuntimeError(name, "Undefined variable '" + name.lexeme + "'.");
}

} // namespace System::Hardware::Scripting::Lang
