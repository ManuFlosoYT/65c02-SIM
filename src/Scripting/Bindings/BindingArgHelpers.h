#pragma once

#include "Scripting/Lang/Value.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>

namespace Hardware::ScriptingBindings {

[[nodiscard]] inline std::optional<int64_t> tryGetInt(
    std::span<const System::Hardware::Scripting::Lang::Value> args,
    std::size_t index) noexcept {
    if (index < args.size()) {
        if (const auto* val = std::get_if<int64_t>(&args[index]); val != nullptr) {
            return *val;
        }
    }
    return std::nullopt;
}

[[nodiscard]] inline std::optional<bool> tryGetBool(
    std::span<const System::Hardware::Scripting::Lang::Value> args,
    std::size_t index) noexcept {
    if (index < args.size()) {
        if (const auto* val = std::get_if<bool>(&args[index]); val != nullptr) {
            return *val;
        }
    }
    return std::nullopt;
}

[[nodiscard]] inline const std::string* tryGetString(
    std::span<const System::Hardware::Scripting::Lang::Value> args,
    std::size_t index) noexcept {
    if (index < args.size()) {
        return std::get_if<std::string>(&args[index]);
    }
    return nullptr;
}

[[nodiscard]] inline bool isAborted(const std::atomic<bool>* abortFlag) noexcept {
    return abortFlag != nullptr && abortFlag->load(std::memory_order_relaxed);
}

}  // namespace Hardware::ScriptingBindings
