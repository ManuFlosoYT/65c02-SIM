#include "BuiltinRegistry.h"
#include <algorithm>
#include <ranges>
#include <utility>

namespace System::Hardware::Scripting::Lang {

void BuiltinRegistry::define(std::string name, BuiltinFunc func) {
    const auto it = builtins_.insert_or_assign(std::move(name), std::move(func)).first;
    const std::string_view key = it->first;
    if (const auto dot = key.find('.'); dot != std::string_view::npos && dot > 0) {
        const std::string_view ns = key.substr(0, dot);
        const std::string_view member = key.substr(dot + 1);
        if (std::ranges::find(namespaces_, ns) == namespaces_.end()) {
            namespaces_.push_back(ns);
        }
        memberBuiltins_[MemberKey{ns, member}] = &it->second;
    }
}

bool BuiltinRegistry::hasNamespace(std::string_view ns) const noexcept {
    return std::ranges::find(namespaces_, ns) != namespaces_.end();
}

const BuiltinFunc* BuiltinRegistry::findMember(std::string_view ns, std::string_view member) const noexcept {
    const auto it = memberBuiltins_.find(MemberKey{ns, member});
    return it != memberBuiltins_.end() ? it->second : nullptr;
}

const BuiltinFunc* BuiltinRegistry::find(std::string_view fullName) const noexcept {
    const auto it = builtins_.find(fullName);
    return it != builtins_.end() ? &it->second : nullptr;
}

} // namespace System::Hardware::Scripting::Lang
