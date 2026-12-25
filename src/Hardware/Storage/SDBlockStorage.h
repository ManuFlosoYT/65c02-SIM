#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "Hardware/Storage/VirtualFAT16Synchronizer.h"

namespace Hardware {

class SDBlockStorage {
   public:
    SDBlockStorage() = default;
    ~SDBlockStorage();

    SDBlockStorage(const SDBlockStorage&) = delete;
    SDBlockStorage& operator=(const SDBlockStorage&) = delete;
    SDBlockStorage(SDBlockStorage&&) = delete;
    SDBlockStorage& operator=(SDBlockStorage&&) = delete;

    [[nodiscard]] static std::filesystem::path PathFromUtf8(std::string_view str);

    bool Mount(const std::string& imagePath);
    bool MountFolder(const std::string& folderPath, bool allowDeletion = false);
    void Unmount();

    bool SyncFromHost();
    bool SyncToHost();

    void ReadBlock(uint32_t lba, std::span<uint8_t, 512> out);
    void WriteBlock(uint32_t lba, std::span<const uint8_t, 512> in);
    void FlushIfDirty() const;

    void RemountFromState(const std::string& savedPath,
                          bool& inOutMounted,
                          bool& inOutReadOnly,
                          uint32_t& inOutTotalBlocks);

    [[nodiscard]] bool IsMounted() const noexcept { return mounted; }
    void SetMounted(bool isMounted) noexcept { mounted = isMounted; }

    [[nodiscard]] const std::string& GetMountedPath() const noexcept { return currentPath; }
    void SetCurrentPath(std::string path) noexcept { currentPath = std::move(path); }

    [[nodiscard]] bool IsFolderMount() const noexcept { return is_folder_mount; }

    [[nodiscard]] bool IsDeletionAllowed() const noexcept { return allow_host_deletion; }
    void SetDeletionAllowed(bool allow) noexcept { allow_host_deletion = allow; }

    [[nodiscard]] bool IsReadOnly() const noexcept { return is_read_only; }
    void SetReadOnly(bool readOnly) noexcept { is_read_only = readOnly; }

    [[nodiscard]] bool IsModified() const noexcept { return is_modified; }
    void SetModified(bool modified) noexcept { is_modified = modified; }

    [[nodiscard]] uint32_t GetTotalBlocks() const noexcept { return total_blocks; }
    void SetTotalBlocks(uint32_t blocks) noexcept { total_blocks = blocks; }

   private:
    struct CacheEntry {
        uint32_t lba = 0;
        bool valid = false;
        bool dirty = false;
        std::array<uint8_t, 512> data{};
    };
    static constexpr size_t kCacheSectors = 32U;
    static constexpr size_t kCacheMask = kCacheSectors - 1U;

    void EnsureSectorCache() const;
    void InvalidateSectorCache() const noexcept;
    void ReadSectorFromFile(uint32_t lba, std::span<uint8_t, 512> out) const;
    void WriteSectorToFile(uint32_t lba, std::span<const uint8_t, 512> in) const;

    // Hot flags/scalars first so mounted sits on the cache line right after SDCard::data_buffer
    uint32_t total_blocks = 0;
    bool mounted = false;
    bool is_folder_mount = false;
    bool allow_host_deletion = false;
    bool is_modified = false;
    bool is_read_only = false;
    mutable bool lastWasWrite = false;
    mutable std::streamoff lastFileOffset = -1;
    mutable std::fstream imageFile;
    mutable std::unique_ptr<std::array<CacheEntry, kCacheSectors>> sectorCache;
    std::unordered_map<std::string, std::filesystem::path> sfnToHostMap;
    std::string currentPath;
    SparseDiskImage virtual_disk;
};

}  // namespace Hardware
