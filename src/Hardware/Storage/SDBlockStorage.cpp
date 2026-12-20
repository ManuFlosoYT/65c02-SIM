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
    total_blocks = 65536;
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
        virtual_disk.clear();
        virtual_disk.shrink_to_fit();
        is_folder_mount = false;
        allow_host_deletion = false;
    }
    if (imageFile.is_open()) {
        if (lastWasWrite) {
            imageFile.flush();
        }
        imageFile.close();
    }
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
    if (imageFile.is_open() && lastWasWrite) {
        imageFile.flush();
        lastWasWrite = false;
    }
    if (!is_folder_mount || currentPath.empty()) {
        return false;
    }
    VirtualFAT16Synchronizer::Extract(virtual_disk, PathFromUtf8(currentPath), sfnToHostMap, allow_host_deletion);
    is_modified = false;
    return true;
}

void SDBlockStorage::ReadBlock(uint32_t lba, std::span<uint8_t, 512> out) {
    if (is_folder_mount) {
        if (lba < total_blocks && (static_cast<size_t>(lba) + 1) * 512 <= virtual_disk.size()) {
            std::memcpy(out.data(), virtual_disk.data() + (static_cast<size_t>(lba) * 512), 512);
        } else {
            std::ranges::fill(out, static_cast<uint8_t>(0xFFU));
        }
        return;
    }

    if (!mounted || !imageFile.is_open()) {
        std::ranges::fill(out, static_cast<uint8_t>(0xFFU));
        return;
    }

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

void SDBlockStorage::WriteBlock(uint32_t lba, std::span<const uint8_t, 512> in) {
    if (is_folder_mount) {
        if (is_read_only) {
            return;
        }
        if (lba < total_blocks && (static_cast<size_t>(lba) + 1) * 512 <= virtual_disk.size()) {
            std::memcpy(virtual_disk.data() + (static_cast<size_t>(lba) * 512), in.data(), 512);
            is_modified = true;
        }
        return;
    }

    if (!mounted || !imageFile.is_open() || is_read_only) {
        return;
    }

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
    is_modified = true;
}

void SDBlockStorage::FlushIfDirty() const {
    if (!is_folder_mount && imageFile.is_open() && lastWasWrite) {
        imageFile.flush();
        lastWasWrite = false;
    }
}

void SDBlockStorage::RemountFromState(const std::string& savedPath,
                                      bool& inOutMounted,
                                      bool& inOutReadOnly,
                                      uint32_t& inOutTotalBlocks) {
    if (imageFile.is_open()) {
        imageFile.close();
    }
    lastFileOffset = -1;
    lastWasWrite = false;
    if (inOutMounted && !savedPath.empty()) {
        const std::filesystem::path fsPath = PathFromUtf8(savedPath);
        if (std::filesystem::is_directory(fsPath)) {
            if (!(is_folder_mount && currentPath == savedPath && !virtual_disk.empty())) {
                if (!MountFolder(savedPath)) {
                    inOutMounted = false;
                }
            }
            if (inOutMounted) {
                inOutTotalBlocks = static_cast<uint32_t>(virtual_disk.size() >> 9U);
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
            } else {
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
