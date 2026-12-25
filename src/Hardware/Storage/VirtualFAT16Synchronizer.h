#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Hardware {

class SparseDiskImage {
public:
    static constexpr size_t kPageSize = 4096U;
    static constexpr size_t kSectorSize = 512U;
    static constexpr size_t kSectorsPerPage = 8U;
    static constexpr size_t kTotalSectors = 65536U;
    static constexpr size_t kTotalPages = kTotalSectors / kSectorsPerPage;
    static constexpr uint16_t kUnallocatedPage = 0xFFFFU;

    SparseDiskImage() { pageMap.fill(kUnallocatedPage); }

    void ReadSector(uint32_t lba, std::span<uint8_t> out) const noexcept {
        const size_t n = std::min(out.size(), kSectorSize);
        if (n == 0U) {
            return;
        }
        if (lba >= kTotalSectors) {
            std::ranges::fill(out.first(n), static_cast<uint8_t>(0U));
            return;
        }
        const size_t pageIdx = static_cast<size_t>(lba) / kSectorsPerPage;
        const uint16_t physIdx = pageMap.at(pageIdx);
        if (physIdx == kUnallocatedPage) {
            std::ranges::fill(out.first(n), static_cast<uint8_t>(0U));
            return;
        }
        const size_t offset = (static_cast<size_t>(lba) % kSectorsPerPage) * kSectorSize;
        std::memcpy(out.data(), pages[physIdx].data() + offset, n);
    }

    void WriteSector(uint32_t lba, std::span<const uint8_t> in) {
        if (lba >= kTotalSectors) {
            return;
        }
        const size_t n = std::min(in.size(), kSectorSize);
        if (n == 0U) {
            return;
        }
        const size_t pageIdx = static_cast<size_t>(lba) / kSectorsPerPage;
        uint16_t physIdx = pageMap.at(pageIdx);
        if (physIdx == kUnallocatedPage) {
            if (std::ranges::all_of(in.first(n), [](uint8_t b) { return b == 0U; })) {
                return;
            }
            physIdx = static_cast<uint16_t>(pages.size());
            pages.emplace_back();
            pageMap.at(pageIdx) = physIdx;
        }
        const size_t offset = (static_cast<size_t>(lba) % kSectorsPerPage) * kSectorSize;
        std::memcpy(pages[physIdx].data() + offset, in.data(), n);
        dirtyPages.set(pageIdx);
    }

    [[nodiscard]] uint8_t ReadByte(size_t diskOffset) const noexcept {
        if (diskOffset >= TotalBytes()) {
            return 0U;
        }
        const size_t pageIdx = diskOffset / kPageSize;
        const uint16_t physIdx = pageMap.at(pageIdx);
        if (physIdx == kUnallocatedPage) {
            return 0U;
        }
        return pages[physIdx].at(diskOffset % kPageSize);
    }

    void ReadBytes(size_t diskOffset, std::span<uint8_t> out) const noexcept {
        if (diskOffset >= TotalBytes() || out.empty()) {
            std::ranges::fill(out, static_cast<uint8_t>(0U));
            return;
        }
        const size_t maxBytes = std::min(out.size(), TotalBytes() - diskOffset);
        size_t done = 0U;
        while (done < maxBytes) {
            const size_t cur = diskOffset + done;
            const size_t pageIdx = cur / kPageSize;
            const size_t pageOff = cur % kPageSize;
            const size_t chunk = std::min(maxBytes - done, kPageSize - pageOff);
            const uint16_t physIdx = pageMap.at(pageIdx);
            if (physIdx == kUnallocatedPage) {
                std::ranges::fill(out.subspan(done, chunk), static_cast<uint8_t>(0U));
            } else {
                std::memcpy(out.data() + done, pages[physIdx].data() + pageOff, chunk);
            }
            done += chunk;
        }
        if (maxBytes < out.size()) {
            std::ranges::fill(out.subspan(maxBytes), static_cast<uint8_t>(0U));
        }
    }

    void WriteBytes(size_t diskOffset, std::span<const uint8_t> data) {
        if (diskOffset >= TotalBytes() || data.empty()) {
            return;
        }
        const size_t maxBytes = std::min(data.size(), TotalBytes() - diskOffset);
        size_t done = 0U;
        while (done < maxBytes) {
            const size_t cur = diskOffset + done;
            const size_t pageIdx = cur / kPageSize;
            const size_t pageOff = cur % kPageSize;
            const size_t chunk = std::min(maxBytes - done, kPageSize - pageOff);
            const auto slice = data.subspan(done, chunk);
            uint16_t physIdx = pageMap.at(pageIdx);
            if (physIdx == kUnallocatedPage) {
                if (std::ranges::all_of(slice, [](uint8_t b) { return b == 0U; })) {
                    done += chunk;
                    continue;
                }
                physIdx = static_cast<uint16_t>(pages.size());
                pages.emplace_back();
                pageMap.at(pageIdx) = physIdx;
            }
            std::memcpy(pages[physIdx].data() + pageOff, slice.data(), chunk);
            done += chunk;
        }
    }

    [[nodiscard]] const std::array<uint8_t, kPageSize>* GetPage(size_t pageIdx) const noexcept {
        if (pageIdx >= kTotalPages) {
            return nullptr;
        }
        const uint16_t physIdx = pageMap.at(pageIdx);
        return (physIdx == kUnallocatedPage) ? nullptr : &pages[physIdx];
    }

    void Clear() noexcept {
        pageMap.fill(kUnallocatedPage);
        pages.clear();
        pages.shrink_to_fit();
        dirtyPages.reset();
    }

    void ClearDirty() noexcept { dirtyPages.reset(); }
    [[nodiscard]] const std::bitset<kTotalPages>& GetDirtyPages() const noexcept { return dirtyPages; }
    [[nodiscard]] size_t GetAllocatedPageCount() const noexcept { return pages.size(); }
    [[nodiscard]] bool Empty() const noexcept { return pages.empty(); }
    [[nodiscard]] static constexpr size_t TotalBytes() noexcept { return kTotalSectors * kSectorSize; }
    [[nodiscard]] static constexpr size_t TotalSectors() noexcept { return kTotalSectors; }

private:
    std::array<uint16_t, kTotalPages> pageMap{};
    std::vector<std::array<uint8_t, kPageSize>> pages;
    std::bitset<kTotalPages> dirtyPages;
};

class VirtualFAT16Synchronizer {
public:
    static std::filesystem::path PathFromUtf8(std::string_view str);
    static bool IsProtectedHostPath(const std::filesystem::path& canPath);
    static std::string GenerateSFN(std::string_view filename, std::set<std::string>& used_sfns);

    static void InitializeDiskLayout(SparseDiskImage& virtual_disk);

    static bool Build(SparseDiskImage& virtual_disk,
                      const std::filesystem::path& hostFolder,
                      std::unordered_map<std::string, std::filesystem::path>& sfnToHostMap);

    static void Extract(const SparseDiskImage& virtual_disk,
                        const std::filesystem::path& hostFolder,
                        const std::unordered_map<std::string, std::filesystem::path>& sfnToHostMap,
                        bool allowDeletion,
                        const std::bitset<SparseDiskImage::kTotalPages>* dirtyPages = nullptr);
};

}  // namespace Hardware
