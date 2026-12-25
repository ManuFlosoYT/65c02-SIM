#pragma once

#include "Environment.h"
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace System::Hardware::Scripting::Lang {

class ScopeStack {
public:
    class Guard {
    public:
        ~Guard();
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
        Guard(Guard&&) = delete;
        Guard& operator=(Guard&&) = delete;

    private:
        friend class ScopeStack;
        Guard(ScopeStack* stack, Environment* previous, std::unique_ptr<Environment> owned) noexcept;

        ScopeStack* stack_ = nullptr;
        Environment* previous_ = nullptr;
        std::unique_ptr<Environment> owned_;
    };

    ScopeStack();
    ~ScopeStack() = default;
    ScopeStack(const ScopeStack&) = delete;
    ScopeStack& operator=(const ScopeStack&) = delete;
    ScopeStack(ScopeStack&&) = delete;
    ScopeStack& operator=(ScopeStack&&) = delete;

    [[nodiscard]] Guard enterScope();

    void define(std::string_view name, Value value) {
        current_->define(name, std::move(value));
    }

    [[nodiscard]] Value get(const Token& name) const {
        return current_->get(name);
    }

    void assign(const Token& name, const Value& value) {
        current_->assign(name, value);
    }

    void resetGlobals() noexcept {
        globals_.reset(nullptr);
        current_ = &globals_;
    }

private:
    Environment globals_;
    Environment* current_ = nullptr;
    std::vector<std::unique_ptr<Environment>> pool_;
};

} // namespace System::Hardware::Scripting::Lang
