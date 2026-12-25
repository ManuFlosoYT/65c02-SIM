#include "Hardware/Core/HardwarePlatform.h"

namespace Hardware::Platform {

std::optional<std::filesystem::file_time_type> TryGetFileLastWriteTime(std::string_view /*path*/) noexcept {
    return std::nullopt;
}

std::string MakeTempDbgPath(std::string_view /*sourceZipPath*/, std::string_view dbgFileName) {
    return "/tmp/" + std::string(dbgFileName);
}

std::string MakeTempSDCardPath(std::string_view /*sourceZipPath*/) {
    return "/tmp/sdcard.img";
}

}  // namespace Hardware::Platform
