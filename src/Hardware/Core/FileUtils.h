#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Hardware::FileUtils {

[[nodiscard]] inline bool ReadBinaryFile(const std::filesystem::path& path, std::vector<uint8_t>& out,
                                         bool allowEmpty = true) {
    out.clear();
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return false;
    }

    const std::streampos endPos = file.tellg();
    if (endPos < 0) {
        return false;
    }
    const auto fileSize = static_cast<size_t>(endPos);
    if (fileSize == 0U) {
        return allowEmpty;
    }

    out.resize(fileSize);
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(fileSize))) {
        out.clear();
        return false;
    }
    return true;
}

[[nodiscard]] inline bool ReadTextFile(const std::filesystem::path& path, std::string& out) {
    out.clear();
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return false;
    }

    const std::streampos endPos = file.tellg();
    if (endPos < 0) {
        return false;
    }
    const auto fileSize = static_cast<size_t>(endPos);
    if (fileSize == 0U) {
        return true;
    }

    out.resize(fileSize);
    file.seekg(0, std::ios::beg);
    if (!file.read(out.data(), static_cast<std::streamsize>(fileSize))) {
        out.clear();
        return false;
    }
    return true;
}

[[nodiscard]] inline bool WriteBinaryFile(const std::filesystem::path& path, std::span<const uint8_t> data,
                                          bool createParents = false, bool allowEmpty = true) {
    if (!allowEmpty && data.empty()) {
        return false;
    }
    if (createParents && path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }
    if (!data.empty()) {
        file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
    file.close();
    return file.good();
}

[[nodiscard]] inline bool WriteTextFile(const std::filesystem::path& path, std::string_view text,
                                        bool createParents = false) {
    if (createParents && path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return false;
    }
    if (!text.empty()) {
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
    }
    file.close();
    return file.good();
}

}  // namespace Hardware::FileUtils
