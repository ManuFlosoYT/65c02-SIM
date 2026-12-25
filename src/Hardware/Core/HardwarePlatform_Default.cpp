#include "Hardware/Core/HardwarePlatform.h"

#include <system_error>
#include <utility>

namespace Hardware::Platform {

std::optional<std::filesystem::file_time_type> TryGetFileLastWriteTime(std::string_view path) noexcept {
    if (path.empty()) {
        return std::nullopt;
    }
    try {
        std::error_code ec;
        const auto mtime = std::filesystem::last_write_time(std::filesystem::path(path), ec);
        if (ec) {
            return std::nullopt;
        }
        return mtime;
    } catch (...) {
        return std::nullopt;
    }
}

std::string MakeTempDbgPath(std::string_view sourceZipPath, std::string_view dbgFileName) {
    std::string prefix = "cart";
    if (!sourceZipPath.empty()) {
        std::string stem = std::filesystem::path(sourceZipPath).stem().string();
        if (!stem.empty()) {
            prefix = std::move(stem);
        }
    }
    return std::filesystem::temp_directory_path().string() + "/65c02sim_" + prefix + "_" +
           std::string(dbgFileName);
}

std::string MakeTempSDCardPath(std::string_view sourceZipPath) {
    return std::filesystem::temp_directory_path().string() + "/65c02sim_" +
           std::filesystem::path(sourceZipPath).filename().string() + ".sdcard.img";
}

}  // namespace Hardware::Platform
