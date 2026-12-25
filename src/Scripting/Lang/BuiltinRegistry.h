#pragma once

#include "Value.h"
#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace System::Hardware::Scripting::Lang {

using BuiltinFunc = std::function<Value(std::span<const Value>)>;

class BuiltinRegistry {
public:
    BuiltinRegistry() = default;
    ~BuiltinRegistry() = default;

    // namespaces_ and memberBuiltins_ store views/pointers into builtins_ node storage.
    BuiltinRegistry(const BuiltinRegistry&) = delete;
    BuiltinRegistry& operator=(const BuiltinRegistry&) = delete;
    BuiltinRegistry(BuiltinRegistry&&) = delete;
    BuiltinRegistry& operator=(BuiltinRegistry&&) = delete;

    void define(std::string name, BuiltinFunc func);

    template <typename F>
        requires (!std::is_invocable_r_v<Value, F&, std::span<const Value>> &&
                  std::is_invocable_r_v<Value, F&, const std::vector<Value>&>)
    void define(std::string name, F func) {
        define(std::move(name), BuiltinFunc(
            [f = std::move(func)](std::span<const Value> args) -> Value {
                std::vector<Value> vec(args.begin(), args.end());
                return f(vec);
            }));
    }

    [[nodiscard]] bool hasNamespace(std::string_view ns) const noexcept;
    [[nodiscard]] const BuiltinFunc* findMember(std::string_view ns, std::string_view member) const noexcept;
    [[nodiscard]] const BuiltinFunc* find(std::string_view fullName) const noexcept;

private:
    struct TransparentStringHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(std::string_view sv) const noexcept {
            return std::hash<std::string_view>{}(sv);
        }

        [[nodiscard]] std::size_t operator()(const std::string& s) const noexcept {
            return std::hash<std::string_view>{}(s);
        }
    };

    struct MemberKey {
        std::string_view object;
        std::string_view member;

        bool operator==(const MemberKey&) const = default;
    };

    struct MemberKeyHash {
        [[nodiscard]] std::size_t operator()(const MemberKey& key) const noexcept {
            const std::size_t h1 = std::hash<std::string_view>{}(key.object);
            const std::size_t h2 = std::hash<std::string_view>{}(key.member);
            return h1 ^ (h2 + static_cast<std::size_t>(0x9e3779b97f4a7c15ULL) + (h1 << 6U) + (h1 >> 2U));
        }
    };

    std::unordered_map<std::string, BuiltinFunc, TransparentStringHash, std::equal_to<>> builtins_;
    std::vector<std::string_view> namespaces_;
    std::unordered_map<MemberKey, const BuiltinFunc*, MemberKeyHash> memberBuiltins_;
};

} // namespace System::Hardware::Scripting::Lang
