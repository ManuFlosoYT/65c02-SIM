#pragma once

#include <atomic>
#include <optional>
#include <string>
#include <string_view>

#include "Hardware/Core/ByteUtils.h"

namespace Hardware::Comm::Platform {

[[nodiscard]] inline std::optional<std::string> ParsePingOutput(std::string_view output) {
    size_t timePos = output.find("time=");
    if (timePos == std::string_view::npos) {
        timePos = output.find("time<");
    }
    if (timePos == std::string_view::npos) {
        return std::nullopt;
    }
    const size_t start = timePos + 5U;
    const size_t end = output.find("ms", start);
    if (end == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view trimmed = ByteUtils::TrimAscii(output.substr(start, end - start));
    if (trimmed.empty()) {
        return std::nullopt;
    }
    return std::string(trimmed);
}

std::optional<std::string> ExecutePing(const std::string& host, const std::atomic<bool>& stopPing);

}  // namespace Hardware::Comm::Platform
