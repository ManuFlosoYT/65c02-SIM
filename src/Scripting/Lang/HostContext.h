#pragma once

#include <concepts>
#include <cstdint>
#include <optional>
#include <string_view>

namespace System::Hardware::Scripting::Lang {

template <typename T>
concept HostContext = requires(const T& ctx, std::string_view name, uint16_t addr) {
    { ctx.resolveVariable(name) } -> std::same_as<std::optional<int64_t>>;
    { ctx.isIndexedSource(name) } -> std::same_as<bool>;
    { ctx.readIndexed(name, addr) } -> std::same_as<int64_t>;
};

struct NullHostContext {
    [[nodiscard]] static constexpr std::optional<int64_t> resolveVariable(std::string_view) noexcept {
        return std::nullopt;
    }

    [[nodiscard]] static constexpr bool isIndexedSource(std::string_view) noexcept {
        return false;
    }

    [[nodiscard]] static constexpr int64_t readIndexed(std::string_view, uint16_t) noexcept {
        return 0;
    }
};

static_assert(HostContext<NullHostContext>);

} // namespace System::Hardware::Scripting::Lang
