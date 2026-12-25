#include "Hardware/Storage/SDBlockStorage.h"

#include <algorithm>
#include <cstring>

#include "Hardware/Core/BinarySerializer.h"
#include "Hardware/Storage/VirtualFAT16Synchronizer.h"

namespace Hardware {

SDBlockStorage::~SDBlockStorage() { Unmount(); }

std::filesystem::path SDBlockStorage::PathFromUtf8(std::string_view str) {
    return VirtualFAT16Synchronizer::PathFromUtf8(str);
}

bool SDBlockStorage::Mount(const std::string& imagePath) {
    const std::filesystem::path fsPath = PathFromUtf8(imagePath);
    if (std::filesystem::is_directory(fsPath)) {
        return MountFolder(imagePath);
    }

    if (mounted) {
        Unmount();
    }

    imageFile.open(fsPath, std::ios::in | std::ios::out | std::ios::binary);
    if (imageFile.is_open()) {
        is_read_only = false;
    } else {
        imageFile.clear();
        imageFile.open(fsPath, std::ios::in | std::ios::binary);
        if (imageFile.is_open()) {
            is_read_only = true;
        } else {
            imageFile.clear();
            imageFile.open(fsPath, std::ios::out | std::ios::binary);
            if (imageFile.is_open()) {
                imageFile.close();
                imageFile.open(fsPath, std::ios::in | std::ios::out | std::ios::binary);
                is_read_only = false;
            }
        }
    }

    if (imageFile.is_open()) {
        currentPath = imagePath;
        mounted = true;

        imageFile.seekg(0, std::ios::end);
        const std::streamoff fileSize = imageFile.tellg();
        total_blocks = (fileSize > 0) ? static_cast<uint32_t>(static_cast<uint64_t>(fileSize) >> 9) : 0U;
        imageFile.seekg(0, std::ios::beg);
        lastFileOffset = -1;
        lastWasWrite = false;
        EnsureSectorCache();
        InvalidateSectorCache();

        is_modified = false;
        return true;
    }
    return false;
}

bool SDBlockStorage::MountFolder(const std::string& folderPath, bool allowDeletion) {
    const std::filesystem::path hostFolder = PathFromUtf8(folderPath);
    if (!std::filesystem::exists(hostFolder) || !std::filesystem::is_directory(hostFolder)) {
        return false;
    }

    std::error_code ec;
    std::filesystem::path canPath = std::filesystem::canonical(hostFolder, ec);
    if (ec || VirtualFAT16Synchronizer::IsProtectedHostPath(canPath)) {
        return false;
    }

    if (std::filesystem::exists(hostFolder / ".65C02_SIM_mount")) {
        allow_host_deletion = true;
    } else {
        allow_host_deletion = allowDeletion;
    }

    if (mounted) {
        Unmount();
    }

    mounted = true;
    is_folder_mount = true;
    currentPath = folderPath;
    total_blocks = static_cast<uint32_t>(SparseDiskImage::kTotalSectors);
    is_read_only = false;
    is_modified = false;

    if (!VirtualFAT16Synchronizer::Build(virtual_disk, hostFolder, sfnToHostMap)) {
        Unmount();
        return false;
    }

    return true;
}

void SDBlockStorage::Unmount() {
    sfnToHostMap.clear();
    if (is_folder_mount) {
        if (is_modified) {
            SyncToHost();
        }
        virtual_disk.Clear();
        is_folder_mount = false;
        allow_host_deletion = false;
    }
    if (imageFile.is_open()) {
        FlushIfDirty();
        imageFile.close();
    }
    sectorCache.reset();
    lastFileOffset = -1;
    lastWasWrite = false;
    mounted = false;
    is_modified = false;
}

bool SDBlockStorage::SyncFromHost() {
    if (!is_folder_mount || currentPath.empty()) {
        return false;
    }
    if (is_modified) {
        SyncToHost();
    }
    return VirtualFAT16Synchronizer::Build(virtual_disk, PathFromUtf8(currentPath), sfnToHostMap);
}

bool SDBlockStorage::SyncToHost() {
    if (imageFile.is_open()) {
        FlushIfDirty();
    }
    if (!is_folder_mount || currentPath.empty()) {
        return false;
    }
    VirtualFAT16Synchronizer::Extract(virtual_disk, PathFromUtf8(currentPath), sfnToHostMap, allow_host_deletion,
                                      &virtual_disk.GetDirtyPages());
    virtual_disk.ClearDirty();
    is_modified = false;
    return true;
}

void SDBlockStorage::EnsureSectorCache() const {
    if (!sectorCache) {
        sectorCache = std::make_unique<std::array<CacheEntry, kCacheSectors>>();
    }
}

void SDBlockStorage::InvalidateSectorCache() const noexcept {
    if (!sectorCache) {
        return;
    }
    for (auto& entry : *sectorCache) {
        entry.valid = false;
        entry.dirty = false;
    }
}

void SDBlockStorage::ReadSectorFromFile(uint32_t lba, std::span<uint8_t, 512> out) const {
    const std::streamoff targetOffset = static_cast<std::streamoff>(lba) * 512;
    if (lastWasWrite) {
        imageFile.flush();
        lastWasWrite = false;
        imageFile.clear();
        imageFile.seekg(targetOffset, std::ios::beg);
    } else if (lastFileOffset != targetOffset || !imageFile.good()) {
        imageFile.clear();
        imageFile.seekg(targetOffset, std::ios::beg);
    }
    BinarySerializer::Deserialize(imageFile, out);
    lastFileOffset = imageFile.good() ? (targetOffset + 512) : -1;
}

void SDBlockStorage::WriteSectorToFile(uint32_t lba, std::span<const uint8_t, 512> in) const {
    const std::streamoff targetOffset = static_cast<std::streamoff>(lba) * 512;
    if (!lastWasWrite || lastFileOffset != targetOffset || !imageFile.good()) {
        imageFile.clear();
        imageFile.seekp(targetOffset, std::ios::beg);
    }
    BinarySerializer::Serialize(imageFile, in);
    if (imageFile.good()) {
        lastFileOffset = targetOffset + 512;
        lastWasWrite = true;
    } else {
        lastFileOffset = -1;
        lastWasWrite = false;
    }
}

void SDBlockStorage::ReadBlock(uint32_t lba, std::span<uint8_t, 512> out) {
    if (is_folder_mount) {
        if (lba < total_blocks && lba < SparseDiskImage::kTotalSectors) {
            virtual_disk.ReadSector(lba, out);
        } else {
            std::ranges::fill(out, static_cast<uint8_t>(0xFFU));
        }
        return;
    }

    if (!mounted || !imageFile.is_open()) {
        std::ranges::fill(out, static_cast<uint8_t>(0xFFU));
        return;
    }

    EnsureSectorCache();
    CacheEntry& entry = sectorCache->at(lba & kCacheMask);
    if (entry.valid && entry.lba == lba) {
        std::memcpy(out.data(), entry.data.data(), 512);
        return;
    }
    if (entry.valid && entry.dirty) {
        WriteSectorToFile(entry.lba, entry.data);
        entry.dirty = false;
    }
    ReadSectorFromFile(lba, entry.data);
    entry.lba = lba;
    entry.valid = true;
    entry.dirty = false;
    std::memcpy(out.data(), entry.data.data(), 512);
}

void SDBlockStorage::WriteBlock(uint32_t lba, std::span<const uint8_t, 512> in) {
    if (is_folder_mount) {
        if (is_read_only) {
            return;
        }
        if (lba < total_blocks && lba < SparseDiskImage::kTotalSectors) {
            virtual_disk.WriteSector(lba, in);
            is_modified = true;
        }
        return;
    }

    if (!mounted || !imageFile.is_open() || is_read_only) {
        return;
    }

    EnsureSectorCache();
    CacheEntry& entry = sectorCache->at(lba & kCacheMask);
    if (entry.valid && entry.dirty && entry.lba != lba) {
        WriteSectorToFile(entry.lba, entry.data);
    }
    std::memcpy(entry.data.data(), in.data(), 512);
    entry.lba = lba;
    entry.valid = true;
    entry.dirty = true;
    is_modified = true;
}

void SDBlockStorage::FlushIfDirty() const {
    if (is_folder_mount || !imageFile.is_open()) {
        return;
    }
    if (sectorCache) {
        for (auto& entry : *sectorCache) {
            if (entry.valid && entry.dirty) {
                WriteSectorToFile(entry.lba, entry.data);
                entry.dirty = false;
            }
        }
    }
    if (lastWasWrite) {
        imageFile.flush();
        lastWasWrite = false;
    }
}

void SDBlockStorage::RemountFromState(const std::string& savedPath,
                                      bool& inOutMounted,
                                      bool& inOutReadOnly,
                                      uint32_t& inOutTotalBlocks) {
    if (imageFile.is_open()) {
        FlushIfDirty();
        imageFile.close();
    }
    InvalidateSectorCache();
    lastFileOffset = -1;
    lastWasWrite = false;
    if (inOutMounted && !savedPath.empty()) {
        const std::filesystem::path fsPath = PathFromUtf8(savedPath);
        if (std::filesystem::is_directory(fsPath)) {
            sectorCache.reset();
            if (!(is_folder_mount && currentPath == savedPath && !virtual_disk.Empty())) {
                if (!MountFolder(savedPath)) {
                    inOutMounted = false;
                }
            }
            if (inOutMounted) {
                inOutTotalBlocks = static_cast<uint32_t>(SparseDiskImage::kTotalSectors);
            }
        } else {
            imageFile.open(fsPath, std::ios::in | std::ios::out | std::ios::binary);
            if (!imageFile.is_open()) {
                imageFile.clear();
                imageFile.open(fsPath, std::ios::in | std::ios::binary);
                if (imageFile.is_open()) {
                    inOutReadOnly = true;
                }
            } else {
                inOutReadOnly = false;
            }
            if (imageFile.is_open()) {
                imageFile.seekg(0, std::ios::end);
                const std::streamoff fileSize = imageFile.tellg();
                inOutTotalBlocks = (fileSize > 0) ? static_cast<uint32_t>(static_cast<uint64_t>(fileSize) >> 9) : 0U;
                imageFile.seekg(0, std::ios::beg);
                EnsureSectorCache();
                InvalidateSectorCache();
            } else {
                sectorCache.reset();
                inOutMounted = false;
            }
        }
    }
    mounted = inOutMounted;
    is_read_only = inOutReadOnly;
    total_blocks = inOutTotalBlocks;
    currentPath = savedPath;
}

}  // namespace Hardware
