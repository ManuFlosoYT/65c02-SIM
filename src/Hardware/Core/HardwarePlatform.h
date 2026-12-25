#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace Hardware::Platform {

[[nodiscard]] std::optional<std::filesystem::file_time_type> TryGetFileLastWriteTime(std::string_view path) noexcept;
[[nodiscard]] std::string MakeTempDbgPath(std::string_view sourceZipPath, std::string_view dbgFileName);
[[nodiscard]] std::string MakeTempSDCardPath(std::string_view sourceZipPath);

}  // namespace Hardware::Platform
