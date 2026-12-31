#pragma once

#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Core/MemoryMap.h"

namespace Hardware::ByteUtils {

inline constexpr std::string_view kHexUpper = "0123456789ABCDEF";
inline constexpr std::string_view kHexLower = "0123456789abcdef";

[[gnu::always_inline]] [[nodiscard]] inline constexpr Word MakeWord(Byte lo, Byte hi) noexcept {
    return static_cast<Word>(static_cast<Word>(lo) | (static_cast<Word>(hi) << 8U));
}

[[nodiscard]] inline constexpr uint16_t ReadLE16(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    return static_cast<uint16_t>(static_cast<uint16_t>(data[offset]) |
                                 (static_cast<uint16_t>(data[offset + 1U]) << 8U));
}

[[nodiscard]] inline constexpr uint32_t ReadLE32(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    return static_cast<uint32_t>(data[offset]) |
           (static_cast<uint32_t>(data[offset + 1U]) << 8U) |
           (static_cast<uint32_t>(data[offset + 2U]) << 16U) |
           (static_cast<uint32_t>(data[offset + 3U]) << 24U);
}

[[nodiscard]] inline constexpr uint16_t ReadBE16(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    return static_cast<uint16_t>((static_cast<uint16_t>(data[offset]) << 8U) |
                                 static_cast<uint16_t>(data[offset + 1U]));
}

[[nodiscard]] inline constexpr uint32_t ReadBE32(std::span<const uint8_t> data, size_t offset = 0) noexcept {
    return (static_cast<uint32_t>(data[offset]) << 24U) |
           (static_cast<uint32_t>(data[offset + 1U]) << 16U) |
           (static_cast<uint32_t>(data[offset + 2U]) << 8U) |
           static_cast<uint32_t>(data[offset + 3U]);
}

inline constexpr void WriteLE16(std::span<uint8_t> data, size_t offset, uint16_t val) noexcept {
    data[offset] = static_cast<uint8_t>(val & 0xFFU);
    data[offset + 1U] = static_cast<uint8_t>((val >> 8U) & 0xFFU);
}

inline void AppendLE16(std::vector<uint8_t>& out, uint16_t val) {
    out.push_back(static_cast<uint8_t>(val & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 8U) & 0xFFU));
}

inline constexpr void WriteLE32(std::span<uint8_t> data, size_t offset, uint32_t val) noexcept {
    data[offset] = static_cast<uint8_t>(val & 0xFFU);
    data[offset + 1U] = static_cast<uint8_t>((val >> 8U) & 0xFFU);
    data[offset + 2U] = static_cast<uint8_t>((val >> 16U) & 0xFFU);
    data[offset + 3U] = static_cast<uint8_t>((val >> 24U) & 0xFFU);
}

inline void AppendLE32(std::vector<uint8_t>& out, uint32_t val) {
    out.push_back(static_cast<uint8_t>(val & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 24U) & 0xFFU));
}

inline constexpr void WriteBE16(std::span<uint8_t> data, size_t offset, uint16_t val) noexcept {
    data[offset] = static_cast<uint8_t>((val >> 8U) & 0xFFU);
    data[offset + 1U] = static_cast<uint8_t>(val & 0xFFU);
}

inline void AppendBE16(std::vector<uint8_t>& out, uint16_t val) {
    out.push_back(static_cast<uint8_t>((val >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>(val & 0xFFU));
}

inline constexpr void WriteBE32(std::span<uint8_t> data, size_t offset, uint32_t val) noexcept {
    data[offset] = static_cast<uint8_t>((val >> 24U) & 0xFFU);
    data[offset + 1U] = static_cast<uint8_t>((val >> 16U) & 0xFFU);
    data[offset + 2U] = static_cast<uint8_t>((val >> 8U) & 0xFFU);
    data[offset + 3U] = static_cast<uint8_t>(val & 0xFFU);
}

inline void AppendBE32(std::vector<uint8_t>& out, uint32_t val) {
    out.push_back(static_cast<uint8_t>((val >> 24U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>(val & 0xFFU));
}

[[nodiscard]] inline constexpr bool IsHexDigit(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

inline constexpr void FormatHex2(Byte val, std::span<char, 2> out, bool upper = true) noexcept {
    const std::string_view digits = upper ? kHexUpper : kHexLower;
    out[0] = digits[(val >> 4U) & 0x0FU];
    out[1] = digits[val & 0x0FU];
}

inline constexpr void FormatHex4(Word val, std::span<char, 4> out, bool upper = true) noexcept {
    const std::string_view digits = upper ? kHexUpper : kHexLower;
    out[0] = digits[(val >> 12U) & 0x0FU];
    out[1] = digits[(val >> 8U) & 0x0FU];
    out[2] = digits[(val >> 4U) & 0x0FU];
    out[3] = digits[val & 0x0FU];
}

[[nodiscard]] inline std::string FormatHex2String(Byte val, bool upper = true) {
    std::array<char, 2> buf{};
    FormatHex2(val, buf, upper);
    return {buf.data(), buf.size()};
}

[[nodiscard]] inline std::string FormatHex4String(Word val, bool upper = true) {
    std::array<char, 4> buf{};
    FormatHex4(val, buf, upper);
    return {buf.data(), buf.size()};
}

[[nodiscard]] inline constexpr char ToLowerAscii(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

[[nodiscard]] inline constexpr char ToUpperAscii(char c) noexcept {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

[[nodiscard]] inline std::string ToLowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char c : sv) {
        out.push_back(ToLowerAscii(c));
    }
    return out;
}

[[nodiscard]] inline constexpr bool IsAsciiSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

[[nodiscard]] inline constexpr std::string_view TrimLeadingSpaces(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) {
        sv.remove_prefix(1);
    }
    return sv;
}

[[nodiscard]] inline constexpr std::string_view TrimAscii(std::string_view sv) noexcept {
    while (!sv.empty() && IsAsciiSpace(sv.front())) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && IsAsciiSpace(sv.back())) {
        sv.remove_suffix(1);
    }
    return sv;
}

template <std::integral T>
[[nodiscard]] inline std::optional<T> ParseInteger(std::string_view sv, bool allowHexPrefix = true,
                                                   bool requireFullMatch = false) noexcept {
    sv = TrimLeadingSpaces(sv);
    if (sv.empty()) {
        return std::nullopt;
    }

    int base = 10;
    const char* first = sv.data();
    const char* last = first + sv.size();
    bool negative = false;

    if constexpr (std::signed_integral<T>) {
        if (allowHexPrefix && sv.size() >= 3U && sv[0] == '-' && sv[1] == '0' &&
            (sv[2] == 'x' || sv[2] == 'X')) {
            negative = true;
            first += 3;
            base = 16;
        }
    }

    if (base == 10 && allowHexPrefix && sv.size() >= 2U && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
        first += 2;
        base = 16;
    }

    if (first == last) {
        return std::nullopt;
    }

    if (negative) {
        using UnsignedT = std::make_unsigned_t<T>;
        UnsignedT mag = 0;
        const auto [ptr, ec] = std::from_chars(first, last, mag, base);
        if (ec != std::errc{} || (requireFullMatch && ptr != last)) {
            return std::nullopt;
        }
        return static_cast<T>(UnsignedT{0} - mag);
    }

    T value = 0;
    const auto [ptr, ec] = std::from_chars(first, last, value, base);
    if (ec != std::errc{} || (requireFullMatch && ptr != last)) {
        return std::nullopt;
    }
    return value;
}

template <std::unsigned_integral T>
[[nodiscard]] inline std::optional<T> ParseHex(std::string_view sv, bool requireFullMatch = false) noexcept {
    sv = TrimLeadingSpaces(sv);
    if (sv.size() >= 2U && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
        sv.remove_prefix(2);
    } else if (!sv.empty() && sv.front() == '$') {
        sv.remove_prefix(1);
    }
    if (sv.empty()) {
        return std::nullopt;
    }
    T value = 0;
    const char* last = sv.data() + sv.size();
    const auto [ptr, ec] = std::from_chars(sv.data(), last, value, 16);
    if (ec != std::errc{} || (requireFullMatch && ptr != last)) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] inline constexpr size_t EncodeUtf8(uint32_t cp, std::array<char, 5>& out,
                                                 bool invalidAsQuestion = false) noexcept {
    if (cp <= 0x7FU) {
        out[0] = static_cast<char>(cp);
        out[1] = '\0';
        return 1U;
    }
    if (cp <= 0x7FFU) {
        out[0] = static_cast<char>(0xC0U | ((cp >> 6U) & 0x1FU));
        out[1] = static_cast<char>(0x80U | (cp & 0x3FU));
        out[2] = '\0';
        return 2U;
    }
    if (cp <= 0xFFFFU) {
        out[0] = static_cast<char>(0xE0U | ((cp >> 12U) & 0x0FU));
        out[1] = static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
        out[2] = static_cast<char>(0x80U | (cp & 0x3FU));
        out[3] = '\0';
        return 3U;
    }
    if (cp <= 0x10FFFFU) {
        out[0] = static_cast<char>(0xF0U | ((cp >> 18U) & 0x07U));
        out[1] = static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU));
        out[2] = static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
        out[3] = static_cast<char>(0x80U | (cp & 0x3FU));
        out[4] = '\0';
        return 4U;
    }
    if (invalidAsQuestion) {
        out[0] = '?';
        out[1] = '\0';
        return 1U;
    }
    out[0] = '\0';
    return 0U;
}

[[nodiscard]] inline constexpr uint32_t Fnv1a32(std::string_view sv) noexcept {
    uint32_t hash = 0x811C9DC5U;
    for (char character : sv) {
        hash ^= static_cast<uint8_t>(character);
        hash *= 0x01000193U;
    }
    return hash;
}

}  // namespace Hardware::ByteUtils
