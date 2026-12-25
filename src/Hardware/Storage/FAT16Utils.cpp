#include "Hardware/Storage/FAT16Utils.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <unordered_map>

#include "Hardware/Storage/VirtualFAT16Synchronizer.h"

namespace Hardware::Storage {

namespace {

bool WriteSparseDiskToFile(const SparseDiskImage& disk, const std::filesystem::path& outputPath) {
    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    constexpr std::array<uint8_t, SparseDiskImage::kPageSize> kZeroPage{};
    for (size_t pageIdx = 0; pageIdx < SparseDiskImage::kTotalPages; ++pageIdx) {
        const auto* page = disk.GetPage(pageIdx);
        const char* src = reinterpret_cast<const char*>(page != nullptr ? page->data() : kZeroPage.data());
        out.write(src, static_cast<std::streamsize>(SparseDiskImage::kPageSize));
        if (!out.good()) {
            return false;
        }
    }
    return out.good();
}

}  // namespace

bool CreateFAT16Image(const std::string& path) {
    SparseDiskImage disk;
    VirtualFAT16Synchronizer::InitializeDiskLayout(disk);
    return WriteSparseDiskToFile(disk, VirtualFAT16Synchronizer::PathFromUtf8(path));
}

bool CreateFAT16FromFolder(const std::string& folderPath, const std::string& outputPath) {
    const std::filesystem::path hostFolder = VirtualFAT16Synchronizer::PathFromUtf8(folderPath);
    std::error_code ec;
    const std::filesystem::path canPath = std::filesystem::canonical(hostFolder, ec);
    if (ec || !std::filesystem::is_directory(canPath, ec) || ec ||
        VirtualFAT16Synchronizer::IsProtectedHostPath(canPath)) {
        return false;
    }

    SparseDiskImage disk;
    std::unordered_map<std::string, std::filesystem::path> sfnToHostMap;
    if (!VirtualFAT16Synchronizer::Build(disk, canPath, sfnToHostMap)) {
        return false;
    }
    return WriteSparseDiskToFile(disk, VirtualFAT16Synchronizer::PathFromUtf8(outputPath));
}

}  // namespace Hardware::Storage
