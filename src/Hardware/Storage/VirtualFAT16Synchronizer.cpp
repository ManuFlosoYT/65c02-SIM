#include "Hardware/Storage/VirtualFAT16Synchronizer.h"
#include "Hardware/Storage/VirtualFATPlatform.h"
#include "Hardware/Core/ByteUtils.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstring>
#include <fstream>
#include <unordered_map>

namespace Hardware {

namespace Platform = Storage::Platform;

namespace FAT16Constants {

inline constexpr size_t kFat1Offset = 2048U;
inline constexpr size_t kFat2Offset = 18432U;
inline constexpr size_t kRootDirOffset = 34816U;
inline constexpr size_t kDataRegionOffset = 51200U;
inline constexpr size_t kClusterSize = 4096U;
inline constexpr size_t kDirEntrySize = 32U;
inline constexpr size_t kMaxRootEntries = 512U;
inline constexpr size_t kDirEntriesPerCluster = kClusterSize / kDirEntrySize;
inline constexpr uint16_t kMaxDataCluster = 8180U;
inline constexpr size_t kClusterBitsetSize = 8192U;
inline constexpr uint16_t kFatEocThreshold = 0xFFF8U;
inline constexpr uint16_t kFatEoc = 0xFFFFU;
inline constexpr uint8_t kAttrVolumeId = 0x08U;
inline constexpr uint8_t kAttrLfn = 0x0FU;
inline constexpr uint8_t kAttrDir = 0x10U;
inline constexpr uint8_t kAttrArchive = 0x20U;

}  // namespace FAT16Constants

std::filesystem::path VirtualFAT16Synchronizer::PathFromUtf8(std::string_view str) {
    return std::filesystem::path(std::u8string(str.begin(), str.end()));
}

namespace {

size_t CleanSfnPart(std::string_view input, std::span<char> out, bool* overflow = nullptr) noexcept {
    size_t len = 0U;
    for (char c : input) {
        const auto uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc) || c == '_' || c == '-' || c == '$' || c == '~') {
            if (len < out.size()) {
                out[len++] = static_cast<char>(std::toupper(uc));
            } else {
                if (overflow != nullptr) {
                    *overflow = true;
                }
                break;
            }
        }
    }
    return len;
}

template <typename GetFatFn, typename CallbackFn>
bool ForEachCluster(uint16_t startCluster, GetFatFn&& getFatEntry, CallbackFn&& fn) {
    std::bitset<FAT16Constants::kClusterBitsetSize> visited;
    uint16_t cur = startCluster;
    while (cur >= 2U && cur < FAT16Constants::kFatEocThreshold) {
        if (cur >= visited.size() || visited.test(cur)) {
            return false;
        }
        visited.set(cur);
        const size_t clusOffset = FAT16Constants::kDataRegionOffset +
                                  static_cast<size_t>(cur - 2U) * FAT16Constants::kClusterSize;
        if (!fn(cur, clusOffset)) {
            return true;
        }
        cur = getFatEntry(cur);
    }
    return true;
}

bool IsPathContainedNorm(const std::filesystem::path& norm_target, const std::filesystem::path& norm_base) {
    auto it_base = norm_base.begin();
    auto it_target = norm_target.begin();
    while (it_base != norm_base.end()) {
        if (it_target == norm_target.end() || !Platform::ComponentEquals(it_base->string(), it_target->string())) {
            return false;
        }
        ++it_base;
        ++it_target;
    }
    return true;
}

bool IsPathContained(const std::filesystem::path& target, const std::filesystem::path& norm_base) {
    try {
        std::error_code ec;
        std::filesystem::path norm_target = std::filesystem::weakly_canonical(target, ec);
        if (ec) return false;
        return IsPathContainedNorm(norm_target, norm_base);
    } catch (...) {
        return false;
    }
}

void GetDosDateTime(const std::filesystem::file_time_type& ft, uint16_t& dosDate, uint16_t& dosTime) {
    dosDate = static_cast<uint16_t>((((2026 - 1980) & 0x7F) << 9) | ((1 & 0x0F) << 5) | (1 & 0x1F));
    dosTime = 0;
    try {
        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(std::chrono::file_clock::to_sys(ft));
        std::time_t cftime = std::chrono::system_clock::to_time_t(sctp);
        std::tm tm_buf{};
        Platform::SafeLocalTime(&cftime, &tm_buf);
        int year = tm_buf.tm_year + 1900;
        if (year < 1980) year = 1980;
        if (year > 2107) year = 2107;
        int month = tm_buf.tm_mon + 1;
        int day = tm_buf.tm_mday;
        int hour = tm_buf.tm_hour;
        int min = tm_buf.tm_min;
        int sec = tm_buf.tm_sec / 2;

        dosDate = static_cast<uint16_t>((((year - 1980) & 0x7F) << 9) | ((month & 0x0F) << 5) | (day & 0x1F));
        dosTime = static_cast<uint16_t>(((hour & 0x1F) << 11) | ((min & 0x3F) << 5) | (sec & 0x1F));
    } catch (...) {
    }
}

}  // namespace

std::string VirtualFAT16Synchronizer::GenerateSFN(std::string_view filename, std::set<std::string>& used_sfns) {
    std::string_view base;
    std::string_view ext;
    const size_t last_dot = filename.find_last_of('.');
    if (last_dot != std::string_view::npos && last_dot > 0) {
        base = filename.substr(0, last_dot);
        ext = filename.substr(last_dot + 1);
    } else {
        base = filename;
    }

    std::array<char, 8> clean_base{};
    bool base_overflow = false;
    size_t clean_base_len = CleanSfnPart(base, clean_base, &base_overflow);

    std::array<char, 3> clean_ext{};
    const size_t clean_ext_len = CleanSfnPart(ext, clean_ext);

    if (clean_base_len == 0) {
        constexpr std::string_view kDefaultBase = "FILE";
        std::memcpy(clean_base.data(), kDefaultBase.data(), kDefaultBase.size());
        clean_base_len = kDefaultBase.size();
    }

    std::array<char, 11> buf{};
    buf.fill(' ');
    std::memcpy(buf.data() + 8, clean_ext.data(), clean_ext_len);

    if (!base_overflow && base.find('.') == std::string_view::npos) {
        std::memcpy(buf.data(), clean_base.data(), clean_base_len);
        std::string sfn(buf.data(), buf.size());
        if (used_sfns.insert(sfn).second) {
            return sfn;
        }
    }

    for (int counter = 1; counter < 1000; ++counter) {
        std::array<char, 5> tag{};
        tag[0] = '~';
        auto [ptr, ec] = std::to_chars(tag.data() + 1, tag.data() + tag.size(), counter);
        (void)ec;
        const size_t tag_len = static_cast<size_t>(ptr - tag.data());
        const size_t prefix_len = std::min<size_t>(clean_base_len, 8 - tag_len);

        std::fill_n(buf.data(), 8, ' ');
        std::memcpy(buf.data(), clean_base.data(), prefix_len);
        std::memcpy(buf.data() + prefix_len, tag.data(), tag_len);
        std::string sfn(buf.data(), buf.size());
        if (used_sfns.insert(sfn).second) {
            return sfn;
        }
    }

    std::fill_n(buf.data(), 8, ' ');
    const size_t prefix_len = std::min<size_t>(clean_base_len, 6);
    std::memcpy(buf.data(), clean_base.data(), prefix_len);
    buf[prefix_len] = '~';
    buf[prefix_len + 1] = '9';
    std::string sfn(buf.data(), buf.size());
    used_sfns.insert(sfn);
    return sfn;
}

bool VirtualFAT16Synchronizer::IsProtectedHostPath(const std::filesystem::path& canPath) {
    if (canPath.empty() || canPath == canPath.root_path()) {
        return true;
    }

    std::vector<std::filesystem::path> protectedDirs = Platform::GetProtectedDirectories();

    for (const auto& dir : protectedDirs) {
        std::error_code ec;
        std::filesystem::path canDir = std::filesystem::canonical(dir, ec);
        if (!ec && std::filesystem::equivalent(canPath, canDir, ec) && !ec) {
            return true;
        }
    }
    return false;
}

void VirtualFAT16Synchronizer::InitializeDiskLayout(SparseDiskImage& virtual_disk) {
    virtual_disk.Clear();

    std::array<uint8_t, SparseDiskImage::kSectorSize> bpb{};
    bpb[0] = 0xEB;
    bpb[1] = 0x3C;
    bpb[2] = 0x90;
    std::memcpy(&bpb[3], "6502SIM ", 8);
    bpb[11] = 0x00;
    bpb[12] = 0x02;
    bpb[13] = 0x08;
    bpb[14] = 0x04;
    bpb[15] = 0x00;
    bpb[16] = 0x02;
    bpb[17] = 0x00;
    bpb[18] = 0x02;
    bpb[19] = 0x00;
    bpb[20] = 0x00;
    bpb[21] = 0xF8;
    bpb[22] = 0x20;
    bpb[23] = 0x00;
    bpb[24] = 0x3F;
    bpb[25] = 0x00;
    bpb[26] = 0xFF;
    bpb[27] = 0x00;
    bpb[28] = 0x00;
    bpb[29] = 0x00;
    bpb[30] = 0x00;
    bpb[31] = 0x00;
    bpb[32] = 0x00;
    bpb[33] = 0x00;
    bpb[34] = 0x01;
    bpb[35] = 0x00;
    bpb[36] = 0x80;
    bpb[37] = 0x00;
    bpb[38] = 0x29;
    bpb[39] = 0x78;
    bpb[40] = 0x56;
    bpb[41] = 0x34;
    bpb[42] = 0x12;
    std::memcpy(&bpb[43], "VIRTUAL FAT", 11);
    std::memcpy(&bpb[54], "FAT16   ", 8);
    bpb[510] = 0x55;
    bpb[511] = 0xAA;
    virtual_disk.WriteBytes(0, bpb);

    constexpr std::array<uint8_t, 4> kFatHeader{0xF8, 0xFF, 0xFF, 0xFF};
    virtual_disk.WriteBytes(FAT16Constants::kFat1Offset, kFatHeader);
    virtual_disk.WriteBytes(FAT16Constants::kFat2Offset, kFatHeader);
    virtual_disk.ClearDirty();
}

bool VirtualFAT16Synchronizer::Build(SparseDiskImage& virtual_disk,
                                    const std::filesystem::path& hostFolder,
                                    std::unordered_map<std::string, std::filesystem::path>& sfnToHostMap) {
    sfnToHostMap.clear();
    if (hostFolder.empty()) {
        return false;
    }

    InitializeDiskLayout(virtual_disk);

    auto setFatEntry = [&virtual_disk](uint16_t cluster, uint16_t val) {
        const size_t f1 = FAT16Constants::kFat1Offset + static_cast<size_t>(cluster) * 2U;
        const size_t f2 = FAT16Constants::kFat2Offset + static_cast<size_t>(cluster) * 2U;
        if (f2 + 1U < SparseDiskImage::TotalBytes()) {
            std::array<uint8_t, 2> entry{};
            ByteUtils::WriteLE16(entry, 0U, val);
            virtual_disk.WriteBytes(f1, entry);
            virtual_disk.WriteBytes(f2, entry);
        }
    };

    uint16_t next_free_cluster = 2;

    auto writeDirEntryAt = [&virtual_disk](size_t offset, std::string_view sfn11, uint8_t attr,
                                           uint16_t date, uint16_t time, uint16_t first_cluster, uint32_t size) {
        if (offset + FAT16Constants::kDirEntrySize <= SparseDiskImage::TotalBytes()) {
            std::array<uint8_t, FAT16Constants::kDirEntrySize> entry{};
            std::memcpy(entry.data(), sfn11.data(), 11);
            entry[11] = attr;
            entry[12] = 0;
            entry[13] = 0;
            ByteUtils::WriteLE16(entry, 14U, time);
            ByteUtils::WriteLE16(entry, 16U, date);
            ByteUtils::WriteLE16(entry, 18U, date);
            entry[20] = 0;
            entry[21] = 0;
            ByteUtils::WriteLE16(entry, 22U, time);
            ByteUtils::WriteLE16(entry, 24U, date);
            ByteUtils::WriteLE16(entry, 26U, first_cluster);
            ByteUtils::WriteLE32(entry, 28U, size);
            virtual_disk.WriteBytes(offset, entry);
        }
    };

    struct SubDirInfo {
        std::filesystem::path host_path;
        uint16_t cluster = 0;
        uint16_t parent_cluster = 0;
    };

    std::error_code ec_root;
    std::filesystem::path root_host = std::filesystem::canonical(hostFolder, ec_root);
    if (ec_root) {
        root_host = hostFolder;
    }

    auto buildDir = [&](auto& self, const std::filesystem::path& dir_path, uint16_t dir_cluster, uint16_t parent_cluster) -> void {
        std::vector<std::pair<std::string, std::filesystem::directory_entry>> items;
        try {
            for (const auto& entry : std::filesystem::directory_iterator(
                     dir_path, std::filesystem::directory_options::skip_permission_denied)) {
                std::string fname = entry.path().filename().string();
                if (fname.empty() || fname[0] == '.') {
                    continue;
                }
                if (std::filesystem::is_symlink(entry.symlink_status())) {
                    if (!IsPathContained(entry.path(), root_host)) {
                        continue;
                    }
                }
                items.emplace_back(std::move(fname), entry);
            }
        } catch (...) {
            return;
        }

        std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

        std::string dirPrefix = dir_path.string();
        dirPrefix.push_back('/');

        std::set<std::string> used_sfns;
        size_t entry_index = 0;
        uint16_t current_dir_cluster = dir_cluster;

        auto writeNextEntry = [&](std::string_view sfn11, uint8_t attr, uint16_t date, uint16_t time, uint16_t first_clus, uint32_t size) {
            if (dir_cluster == 0) {
                if (entry_index < FAT16Constants::kMaxRootEntries) {
                    size_t offset = FAT16Constants::kRootDirOffset + entry_index * FAT16Constants::kDirEntrySize;
                    writeDirEntryAt(offset, sfn11, attr, date, time, first_clus, size);
                    entry_index++;
                }
            } else {
                if (entry_index > 0 && (entry_index % FAT16Constants::kDirEntriesPerCluster) == 0) {
                    if (next_free_cluster > FAT16Constants::kMaxDataCluster) {
                        return;
                    }
                    uint16_t new_cluster = next_free_cluster++;
                    setFatEntry(current_dir_cluster, new_cluster);
                    setFatEntry(new_cluster, FAT16Constants::kFatEoc);
                    current_dir_cluster = new_cluster;
                }
                size_t offset = FAT16Constants::kDataRegionOffset +
                                static_cast<size_t>(current_dir_cluster - 2) * FAT16Constants::kClusterSize +
                                (entry_index % FAT16Constants::kDirEntriesPerCluster) * FAT16Constants::kDirEntrySize;
                writeDirEntryAt(offset, sfn11, attr, date, time, first_clus, size);
                entry_index++;
            }
        };

        if (dir_cluster != 0) {
            uint16_t date = 0;
            uint16_t time = 0;
            GetDosDateTime(std::filesystem::file_time_type::clock::now(), date, time);
            writeNextEntry(".          ", FAT16Constants::kAttrDir, date, time, dir_cluster, 0);
            writeNextEntry("..         ", FAT16Constants::kAttrDir, date, time, parent_cluster, 0);
        }

        std::vector<SubDirInfo> subdirs_to_process;

        for (const auto& [fname, item] : items) {
            std::string sfn = GenerateSFN(fname, used_sfns);
            sfnToHostMap[dirPrefix + sfn] = item.path();

            std::error_code ec;
            uint16_t date = 0;
            uint16_t time = 0;
            auto lwt = item.last_write_time(ec);
            if (!ec) {
                GetDosDateTime(lwt, date, time);
            } else {
                GetDosDateTime(std::filesystem::file_time_type::clock::now(), date, time);
            }

            if (item.is_directory(ec)) {
                if (next_free_cluster > FAT16Constants::kMaxDataCluster) {
                    continue;
                }
                uint16_t sub_cluster = next_free_cluster++;
                setFatEntry(sub_cluster, FAT16Constants::kFatEoc);
                writeNextEntry(sfn, FAT16Constants::kAttrDir, date, time, sub_cluster, 0);
                subdirs_to_process.push_back({item.path(), sub_cluster, dir_cluster});
            } else if (item.is_regular_file(ec)) {
                uintmax_t fsize = item.file_size(ec);
                if (ec || fsize > 30 * 1024 * 1024) {
                    continue;
                }
                uint16_t first_clus = 0;
                if (fsize > 0) {
                    uint32_t clusters_needed =
                        static_cast<uint32_t>((fsize + FAT16Constants::kClusterSize - 1U) / FAT16Constants::kClusterSize);
                    if (next_free_cluster + clusters_needed > FAT16Constants::kMaxDataCluster) {
                        continue;
                    }
                    first_clus = next_free_cluster;
                    std::array<uint8_t, SparseDiskImage::kPageSize> chunkBuf{};
                    std::ifstream fin(item.path(), std::ios::binary);
                    uintmax_t remaining = fsize;
                    for (uint32_t c = 0; c < clusters_needed; ++c) {
                        uint16_t cur_clus = next_free_cluster++;
                        uint16_t next_clus = (c + 1 < clusters_needed) ? next_free_cluster : FAT16Constants::kFatEoc;
                        setFatEntry(cur_clus, next_clus);
                        if (remaining > 0U) {
                            const size_t toRead = static_cast<size_t>(std::min<uintmax_t>(remaining, chunkBuf.size()));
                            fin.read(reinterpret_cast<char*>(chunkBuf.data()), static_cast<std::streamsize>(toRead));
                            const std::streamsize got = fin.gcount();
                            if (got > 0) {
                                const size_t clus_offset = FAT16Constants::kDataRegionOffset +
                                                           static_cast<size_t>(cur_clus - 2U) * FAT16Constants::kClusterSize;
                                virtual_disk.WriteBytes(clus_offset, std::span<const uint8_t>(chunkBuf.data(), static_cast<size_t>(got)));
                            }
                            remaining -= toRead;
                        }
                    }
                }
                writeNextEntry(sfn, FAT16Constants::kAttrArchive, date, time, first_clus, static_cast<uint32_t>(fsize));
            }
        }

        for (const auto& sub : subdirs_to_process) {
            self(self, sub.host_path, sub.cluster, sub.parent_cluster);
        }
    };

    buildDir(buildDir, root_host, 0, 0);
    virtual_disk.ClearDirty();
    return true;
}

void VirtualFAT16Synchronizer::Extract(const SparseDiskImage& virtual_disk,
                                       const std::filesystem::path& hostFolder,
                                       const std::unordered_map<std::string, std::filesystem::path>& sfnToHostMap,
                                       bool allowDeletion,
                                       const std::bitset<SparseDiskImage::kTotalPages>* dirtyPages) {
    if (hostFolder.empty() || virtual_disk.Empty()) {
        return;
    }

    std::error_code ec;
    std::filesystem::path root_host = std::filesystem::canonical(hostFolder, ec);
    if (ec) {
        return;
    }

    auto getFatEntry = [&virtual_disk](uint16_t cluster) -> uint16_t {
        const size_t offset = FAT16Constants::kFat1Offset + static_cast<size_t>(cluster) * 2U;
        if (offset + 1U >= SparseDiskImage::TotalBytes()) {
            return FAT16Constants::kFatEoc;
        }
        std::array<uint8_t, 2> raw{};
        virtual_disk.ReadBytes(offset, raw);
        return ByteUtils::ReadLE16(raw, 0U);
    };

    auto isRangeDirty = [dirtyPages](size_t offset, size_t len) -> bool {
        if (dirtyPages == nullptr || len == 0U) {
            return true;
        }
        const size_t firstPage = offset / SparseDiskImage::kPageSize;
        const size_t lastPage = (offset + len - 1U) / SparseDiskImage::kPageSize;
        for (size_t p = firstPage; p <= lastPage && p < SparseDiskImage::kTotalPages; ++p) {
            if (dirtyPages->test(p)) {
                return true;
            }
        }
        return false;
    };

    std::set<std::filesystem::path> synced_paths;

    auto processDir = [&](auto& self, uint16_t start_cluster, const std::filesystem::path& host_dir) -> void {
        bool dirMapBuilt = false;
        std::unordered_map<std::string, std::string> lowerToNameMap;
        std::string sfnKeyPrefix = host_dir.string();
        sfnKeyPrefix.push_back('/');

        auto lookupCaseInsensitiveName = [&](std::string_view sfnName) -> std::string {
            if (!dirMapBuilt) {
                dirMapBuilt = true;
                std::error_code ec_dir;
                if (std::filesystem::exists(host_dir, ec_dir)) {
                    for (const auto& dirEntry : std::filesystem::directory_iterator(
                             host_dir, std::filesystem::directory_options::skip_permission_denied, ec_dir)) {
                        std::string curName = dirEntry.path().filename().string();
                        lowerToNameMap.try_emplace(ByteUtils::ToLowerAscii(curName), std::move(curName));
                    }
                }
            }
            auto found = lowerToNameMap.find(ByteUtils::ToLowerAscii(sfnName));
            if (found != lowerToNameMap.end()) {
                return found->second;
            }
            return std::string(sfnName);
        };

        auto processEntry = [&](size_t offset) -> bool {
            if (offset + FAT16Constants::kDirEntrySize > SparseDiskImage::TotalBytes()) {
                return false;
            }
            std::array<uint8_t, FAT16Constants::kDirEntrySize> entry{};
            virtual_disk.ReadBytes(offset, entry);
            const uint8_t first_byte = entry[0];
            if (first_byte == 0x00) {
                return false;
            }
            if (first_byte == 0xE5 || first_byte == 0x2E) {
                return true;
            }
            const uint8_t attr = entry[11];
            if (attr == FAT16Constants::kAttrLfn || (attr & FAT16Constants::kAttrVolumeId) != 0U) {
                return true;
            }

            std::array<char, 13> sfnNameBuf{};
            size_t nameLen = 0;
            for (size_t i = 0; i < 8; ++i) {
                const char c = static_cast<char>(entry.at(i));
                if (c != ' ') {
                    sfnNameBuf.at(nameLen++) = c;
                }
            }
            if (nameLen == 0) {
                return true;
            }
            size_t totalLen = nameLen;
            bool hasExt = false;
            for (size_t i = 8; i < 11; ++i) {
                const char c = static_cast<char>(entry.at(i));
                if (c != ' ') {
                    if (!hasExt) {
                        sfnNameBuf.at(totalLen++) = '.';
                        hasExt = true;
                    }
                    sfnNameBuf.at(totalLen++) = c;
                }
            }
            const std::string_view sfn_name(sfnNameBuf.data(), totalLen);

            std::string sfnKey = sfnKeyPrefix;
            sfnKey.append(reinterpret_cast<const char*>(entry.data()), 11);
            bool from_sfn_map = false;
            std::filesystem::path host_target;
            std::error_code ec_local;
            auto it = sfnToHostMap.find(sfnKey);
            if (it != sfnToHostMap.end() && std::filesystem::exists(it->second, ec_local)) {
                host_target = it->second;
                from_sfn_map = true;
            } else {
                host_target = host_dir / lookupCaseInsensitiveName(sfn_name);
            }

            std::filesystem::path weakly_target;
            if (from_sfn_map) {
                weakly_target = host_target;
            } else {
                weakly_target = std::filesystem::weakly_canonical(host_target, ec_local);
                if (ec_local || !IsPathContainedNorm(weakly_target, root_host)) {
                    return true;
                }
            }

            const uint16_t first_cluster = ByteUtils::ReadLE16(entry, 26U);
            const uint32_t file_size = ByteUtils::ReadLE32(entry, 28U);

            if (allowDeletion) {
                synced_paths.insert(weakly_target);
            }

            if ((attr & FAT16Constants::kAttrDir) != 0U) {
                std::filesystem::create_directories(host_target, ec_local);
                if (first_cluster >= 2) {
                    self(self, first_cluster, host_target);
                }
            } else {
                bool need_write = true;
                if (std::filesystem::is_regular_file(host_target, ec_local) && !ec_local) {
                    const uintmax_t host_size = std::filesystem::file_size(host_target, ec_local);
                    if (!ec_local && host_size == file_size) {
                        if (file_size == 0) {
                            need_write = false;
                        } else {
                            bool anyDirty = (dirtyPages == nullptr) || isRangeDirty(offset, FAT16Constants::kDirEntrySize);
                            if (!anyDirty) {
                                uint32_t left = file_size;
                                const bool chainValid = ForEachCluster(
                                    first_cluster, getFatEntry, [&](uint16_t cur, size_t clus_offset) {
                                        if (left == 0U) {
                                            return false;
                                        }
                                        const size_t fat_offset = FAT16Constants::kFat1Offset +
                                                                  static_cast<size_t>(cur) * 2U;
                                        const size_t chunk = std::min<size_t>(left, FAT16Constants::kClusterSize);
                                        if (isRangeDirty(fat_offset, 2U) || isRangeDirty(clus_offset, chunk)) {
                                            anyDirty = true;
                                            return false;
                                        }
                                        left -= static_cast<uint32_t>(chunk);
                                        return true;
                                    });
                                if (!chainValid || left != 0U) {
                                    anyDirty = true;
                                }
                            }

                            if (!anyDirty) {
                                need_write = false;
                            } else {
                                std::ifstream in_check(host_target, std::ios::binary);
                                if (in_check.is_open()) {
                                    std::array<char, FAT16Constants::kClusterSize> host_buf{};
                                    std::array<uint8_t, FAT16Constants::kClusterSize> disk_buf{};
                                    uint32_t left = file_size;
                                    bool match = true;
                                    const bool chainValid = ForEachCluster(
                                        first_cluster, getFatEntry, [&](uint16_t /*cur*/, size_t clus_offset) {
                                            if (left == 0U) {
                                                return false;
                                            }
                                            const size_t chunk = std::min<size_t>(left, FAT16Constants::kClusterSize);
                                            if (clus_offset + chunk > SparseDiskImage::TotalBytes()) {
                                                match = false;
                                                return false;
                                            }
                                            virtual_disk.ReadBytes(clus_offset, std::span<uint8_t>(disk_buf.data(), chunk));
                                            in_check.read(host_buf.data(), static_cast<std::streamsize>(chunk));
                                            if (!in_check || std::memcmp(host_buf.data(), disk_buf.data(), chunk) != 0) {
                                                match = false;
                                                return false;
                                            }
                                            left -= static_cast<uint32_t>(chunk);
                                            return true;
                                        });
                                    if (chainValid && match && left == 0U) {
                                        need_write = false;
                                    }
                                }
                            }
                        }
                    }
                }

                if (need_write) {
                    std::filesystem::create_directories(host_target.parent_path(), ec_local);
                    std::ofstream out_file(host_target, std::ios::binary | std::ios::trunc);
                    if (out_file.is_open()) {
                        std::array<uint8_t, FAT16Constants::kClusterSize> disk_buf{};
                        uint32_t left = file_size;
                        ForEachCluster(first_cluster, getFatEntry, [&](uint16_t /*cur*/, size_t clus_offset) {
                            if (left == 0U) {
                                return false;
                            }
                            const size_t chunk = std::min<size_t>(left, FAT16Constants::kClusterSize);
                            if (clus_offset + chunk > SparseDiskImage::TotalBytes()) {
                                return false;
                            }
                            virtual_disk.ReadBytes(clus_offset, std::span<uint8_t>(disk_buf.data(), chunk));
                            out_file.write(reinterpret_cast<const char*>(disk_buf.data()),
                                           static_cast<std::streamsize>(chunk));
                            left -= static_cast<uint32_t>(chunk);
                            return true;
                        });
                    }
                }
            }
            return true;
        };

        if (start_cluster == 0) {
            for (size_t i = 0; i < FAT16Constants::kMaxRootEntries; ++i) {
                if (!processEntry(FAT16Constants::kRootDirOffset + i * FAT16Constants::kDirEntrySize)) {
                    break;
                }
            }
        } else {
            ForEachCluster(start_cluster, getFatEntry, [&](uint16_t /*clus*/, size_t clus_offset) {
                if (clus_offset + FAT16Constants::kClusterSize > SparseDiskImage::TotalBytes()) {
                    return false;
                }
                for (size_t i = 0; i < FAT16Constants::kDirEntriesPerCluster; ++i) {
                    if (!processEntry(clus_offset + i * FAT16Constants::kDirEntrySize)) {
                        return false;
                    }
                }
                return true;
            });
        }
    };

    processDir(processDir, 0, root_host);

    if (allowDeletion) {
        std::vector<std::filesystem::path> host_items;
        try {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(
                     root_host, std::filesystem::directory_options::skip_permission_denied)) {
                std::string fname = entry.path().filename().string();
                if (!fname.empty() && fname[0] == '.') {
                    continue;
                }
                host_items.push_back(entry.path());
            }
        } catch (...) {
        }

        std::sort(host_items.begin(), host_items.end(), [](const auto& a, const auto& b) {
            return a.string().length() > b.string().length();
        });

        for (const auto& item : host_items) {
            std::error_code ec_del;
            std::filesystem::path can_item = std::filesystem::weakly_canonical(item, ec_del);
            if (ec_del) {
                continue;
            }
            if (synced_paths.find(can_item) == synced_paths.end()) {
                std::filesystem::remove(item, ec_del);
            }
        }
    }
}

}  // namespace Hardware
