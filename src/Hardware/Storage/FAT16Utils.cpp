#include "Hardware/Storage/FAT16Utils.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

#include "Hardware/Storage/VirtualFAT16Synchronizer.h"

namespace Hardware::Storage {

bool CreateFAT16Image(const std::string& path) {
    std::vector<uint8_t> disk;
    VirtualFAT16Synchronizer::InitializeDiskLayout(disk);

    std::ofstream file(VirtualFAT16Synchronizer::PathFromUtf8(path), std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file.write(reinterpret_cast<const char*>(disk.data()), static_cast<std::streamsize>(disk.size()));
    return file.good();
}

bool CreateFAT16FromFolder(const std::string& folderPath, const std::string& outputPath) {
    const std::filesystem::path hostFolder = VirtualFAT16Synchronizer::PathFromUtf8(folderPath);
    std::error_code ec;
    const std::filesystem::path canPath = std::filesystem::canonical(hostFolder, ec);
    if (ec || !std::filesystem::is_directory(canPath, ec) || ec ||
        VirtualFAT16Synchronizer::IsProtectedHostPath(canPath)) {
        return false;
    }

    std::vector<uint8_t> disk;
    std::unordered_map<std::string, std::filesystem::path> sfnToHostMap;
    if (!VirtualFAT16Synchronizer::Build(disk, canPath, sfnToHostMap)) {
        return false;
    }
    std::ofstream out(VirtualFAT16Synchronizer::PathFromUtf8(outputPath), std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(reinterpret_cast<const char*>(disk.data()), static_cast<std::streamsize>(disk.size()));
    return out.good();
}

}  // namespace Hardware::Storage
