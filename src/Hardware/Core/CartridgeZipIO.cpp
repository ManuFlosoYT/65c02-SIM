#include "Hardware/Core/CartridgeZipIO.h"
#include "Hardware/Core/CartridgeManifestParser.h"

#include <miniz.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <span>
#include <vector>

namespace gsl {
template <typename T>
using owner = T;
}

namespace Core {

namespace {

bool ExtractEntryToVector(mz_zip_archive* zip_archive, const char* filename, std::vector<uint8_t>& outData) {
    mz_uint32 fileIndex = 0;
    if (mz_zip_reader_locate_file_v2(zip_archive, filename, nullptr, 0, &fileIndex) == MZ_FALSE) {
        return false;
    }
    mz_zip_archive_file_stat fileStat{};
    if (mz_zip_reader_file_stat(zip_archive, fileIndex, &fileStat) == MZ_FALSE) {
        return false;
    }
    outData.resize(static_cast<size_t>(fileStat.m_uncomp_size));
    if (!outData.empty() &&
        mz_zip_reader_extract_to_mem(zip_archive, fileIndex, outData.data(), outData.size(), 0) == MZ_FALSE) {
        outData.clear();
        return false;
    }
    return true;
}

}  // namespace

bool CartridgeZipIO::ReplaceFileWithBackup(const std::filesystem::path& sourceZipPath, const std::filesystem::path& tempZipPath) {
    std::filesystem::path backupZipPath = sourceZipPath;
    backupZipPath += ".bak";

    std::error_code errorCode;
    std::filesystem::remove(backupZipPath, errorCode);

    errorCode.clear();
    if (std::filesystem::exists(sourceZipPath)) {
        std::filesystem::rename(sourceZipPath, backupZipPath, errorCode);
        if (errorCode) {
            std::filesystem::remove(tempZipPath);
            return false;
        }
    }

    errorCode.clear();
    std::filesystem::rename(tempZipPath, sourceZipPath, errorCode);
    if (errorCode) {
        if (std::filesystem::exists(backupZipPath)) {
            std::error_code restoreErrorCode;
            std::filesystem::rename(backupZipPath, sourceZipPath, restoreErrorCode);
        }
        std::filesystem::remove(tempZipPath);
        return false;
    }

    std::filesystem::remove(backupZipPath, errorCode);
    return true;
}

bool CartridgeZipIO::Load(const std::string& path, Cartridge& outCartridge, std::string& errorMsg) {
    outCartridge = Cartridge{};
    mz_zip_archive zip_archive;
    memset(&zip_archive, 0, sizeof(zip_archive));

    if (mz_zip_reader_init_file(&zip_archive, path.c_str(), 0) == MZ_FALSE) {
        errorMsg = "Failed to open ZIP file: " + path;
        return false;
    }

    outCartridge.sourceZipPath = path;
    bool success = LoadInternal(&zip_archive, outCartridge, errorMsg);
    mz_zip_reader_end(&zip_archive);
    return success;
}

bool CartridgeZipIO::LoadFromMemory(std::span<const uint8_t> data, Cartridge& outCartridge, std::string& errorMsg) {
    outCartridge = Cartridge{};
    mz_zip_archive zip_archive;
    memset(&zip_archive, 0, sizeof(zip_archive));

    if (mz_zip_reader_init_mem(&zip_archive, data.data(), data.size(), 0) == MZ_FALSE) {
        errorMsg = "Failed to open ZIP from memory";
        return false;
    }

    bool success = LoadInternal(&zip_archive, outCartridge, errorMsg);
    mz_zip_reader_end(&zip_archive);
    return success;
}

bool CartridgeZipIO::LoadFromMemory(const uint8_t* data, size_t size, Cartridge& outCartridge, std::string& errorMsg) {
    return LoadFromMemory(std::span<const uint8_t>(data, size), outCartridge, errorMsg);
}

bool CartridgeZipIO::LoadInternal(void* zip_archive_ptr, Cartridge& outCartridge, std::string& errorMsg) {
    auto* zip_archive = static_cast<mz_zip_archive*>(zip_archive_ptr);

    mz_uint32 manifestIndex = 0;
    if (mz_zip_reader_locate_file_v2(zip_archive, "manifest.json", nullptr, 0, &manifestIndex) == MZ_FALSE) {
        errorMsg = "Cartridge is missing manifest.json";
        return false;
    }
    mz_zip_archive_file_stat manifestStat{};
    if (mz_zip_reader_file_stat(zip_archive, manifestIndex, &manifestStat) == MZ_FALSE) {
        errorMsg = "Cartridge is missing manifest.json";
        return false;
    }
    std::string manifestStr(static_cast<size_t>(manifestStat.m_uncomp_size), '\0');
    if (!manifestStr.empty() &&
        mz_zip_reader_extract_to_mem(zip_archive, manifestIndex, manifestStr.data(), manifestStr.size(), 0) ==
            MZ_FALSE) {
        errorMsg = "Failed to extract manifest.json";
        return false;
    }

    try {
        auto manifestJson = nlohmann::json::parse(manifestStr);
        CartridgeManifestParser::ParseMetadata(manifestJson, outCartridge);
        CartridgeManifestParser::ParseConfig(manifestJson, outCartridge);
        CartridgeManifestParser::ParseBus(manifestJson, outCartridge);

        outCartridge.version = manifestJson.value("version", "1.0");
        outCartridge.romFileName = manifestJson.value("rom", "");
        outCartridge.vramFileName = manifestJson.value("vram", "");

        if (!outCartridge.romFileName.empty()) {
            if (!ReadRomData(zip_archive, outCartridge.romFileName, outCartridge, errorMsg)) {
                return false;
            }
        }

        if (!outCartridge.vramFileName.empty()) {
            if (!ReadVramData(zip_archive, outCartridge.vramFileName, outCartridge, errorMsg)) {
                return false;
            }
        }

        if (outCartridge.romFileName.empty() && outCartridge.vramFileName.empty()) {
            errorMsg = "Cartridge is missing ROM/VRAM data";
            return false;
        }

        if (manifestJson.contains("dbg") && manifestJson["dbg"].is_string()) {
            outCartridge.dbgFileName = manifestJson["dbg"].get<std::string>();
        } else if (manifestJson.contains("elf") && manifestJson["elf"].is_string()) {
            outCartridge.dbgFileName = manifestJson["elf"].get<std::string>();
        } else if (manifestJson.contains("symbols") && manifestJson["symbols"].is_string()) {
            outCartridge.dbgFileName = manifestJson["symbols"].get<std::string>();
        }

        ExtractDbgData(zip_archive, outCartridge);

        if (!ExtractSDCard(zip_archive, outCartridge, errorMsg)) {
            return false;
        }

        outCartridge.loaded = true;
    } catch (const std::exception& e) {
        errorMsg = "Failed to parse manifest.json: " + std::string(e.what());
        return false;
    }

    return true;
}

bool CartridgeZipIO::ExtractDbgData(void* zip_archive_ptr, Cartridge& outCartridge) {
    auto* zip_archive = static_cast<mz_zip_archive*>(zip_archive_ptr);
    if (outCartridge.dbgFileName.empty()) {
        if (mz_zip_reader_locate_file(zip_archive, "rom.dbg", nullptr, 0) >= 0) {
            outCartridge.dbgFileName = "rom.dbg";
        } else if (mz_zip_reader_locate_file(zip_archive, "rom.elf", nullptr, 0) >= 0) {
            outCartridge.dbgFileName = "rom.elf";
        }
    }

    if (!outCartridge.dbgFileName.empty()) {
        if (ExtractEntryToVector(zip_archive, outCartridge.dbgFileName.c_str(), outCartridge.dbgData)) {
            std::string tempDbgPath;
#ifdef TARGET_WASM
            tempDbgPath = "/tmp/" + outCartridge.dbgFileName;
#else
            std::string prefix = "cart";
            if (!outCartridge.sourceZipPath.empty()) {
                std::string stem = std::filesystem::path(outCartridge.sourceZipPath).stem().string();
                if (!stem.empty()) {
                    prefix = stem;
                }
            }
            tempDbgPath = std::filesystem::temp_directory_path().string() + "/65c02sim_" + prefix + "_" +
                          outCartridge.dbgFileName;
#endif
            gsl::owner<FILE*> dbgFile = fopen(tempDbgPath.c_str(), "wb");
            if (dbgFile != nullptr) {
                if (fwrite(outCartridge.dbgData.data(), 1, outCartridge.dbgData.size(), dbgFile) ==
                    outCartridge.dbgData.size()) {
                    outCartridge.dbgFilePath = tempDbgPath;
                }
                fclose(dbgFile);
            }
            return true;
        }
    }
    return false;
}

bool CartridgeZipIO::ExtractSDCard(void* zip_archive_ptr, Cartridge& outCartridge, std::string& errorMsg) {
    auto* zip_archive = static_cast<mz_zip_archive*>(zip_archive_ptr);
    mz_uint32 sdIndex = 0;
    if (mz_zip_reader_locate_file_v2(zip_archive, "sdcard.img", nullptr, 0, &sdIndex) == MZ_FALSE) {
        return true;
    }

    std::string tempPath;
#ifdef TARGET_WASM
    tempPath = "/tmp/sdcard.img";
#else
    tempPath = std::filesystem::temp_directory_path().string() + "/65c02sim_" +
               std::filesystem::path(outCartridge.sourceZipPath).filename().string() + ".sdcard.img";
#endif
    // Stream directly to disk to avoid buffering multi-MB SD images in RAM.
    if (mz_zip_reader_extract_to_file(zip_archive, sdIndex, tempPath.c_str(), 0) == MZ_FALSE) {
        errorMsg = "Failed to extract temporary SD card file";
        return false;
    }
    outCartridge.sdCardPath = tempPath;
    return true;
}

bool CartridgeZipIO::ReadRomData(void* zip_archive, const std::string& romFileName, Cartridge& outCartridge,
                                 std::string& errorMsg) {
    if (!ExtractEntryToVector(static_cast<mz_zip_archive*>(zip_archive), romFileName.c_str(), outCartridge.romData)) {
        errorMsg = "Cartridge is missing ROM file: " + romFileName;
        return false;
    }
    return true;
}

bool CartridgeZipIO::ReadVramData(void* zip_archive, const std::string& vramFileName, Cartridge& outCartridge,
                                  std::string& errorMsg) {
    if (!ExtractEntryToVector(static_cast<mz_zip_archive*>(zip_archive), vramFileName.c_str(), outCartridge.vramData)) {
        errorMsg = "Cartridge is missing VRAM file: " + vramFileName;
        return false;
    }
    return true;
}

bool CartridgeZipIO::SaveSDToZip(const Cartridge& cart) {
    if (cart.sdCardPath.empty() || cart.sourceZipPath.empty()) {
        return false;
    }

    std::filesystem::path sourceZipPath(cart.sourceZipPath);
    std::filesystem::path tempZipPath = sourceZipPath;
    tempZipPath += ".tmp";
    std::string tempZip = tempZipPath.string();
    mz_zip_archive src_archive;
    mz_zip_archive dst_archive;
    memset(&src_archive, 0, sizeof(src_archive));
    memset(&dst_archive, 0, sizeof(dst_archive));

    if (mz_zip_reader_init_file(&src_archive, cart.sourceZipPath.c_str(), 0) == MZ_FALSE) {
        return false;
    }

    if (mz_zip_writer_init_file(&dst_archive, tempZip.c_str(), 0) == MZ_FALSE) {
        mz_zip_reader_end(&src_archive);
        return false;
    }

    bool sdUpdated = false;
    mz_uint numFiles = mz_zip_reader_get_num_files(&src_archive);
    for (mz_uint i = 0; i < numFiles; i++) {
        mz_zip_archive_file_stat file_stat;
        if (mz_zip_reader_file_stat(&src_archive, i, &file_stat) == MZ_FALSE) {
            continue;
        }

        if (strcmp(file_stat.m_filename, "sdcard.img") == 0) {
            if (mz_zip_writer_add_file(&dst_archive, "sdcard.img", cart.sdCardPath.c_str(), nullptr, 0,
                                       MZ_BEST_COMPRESSION) == MZ_FALSE) {
                mz_zip_reader_end(&src_archive);
                mz_zip_writer_end(&dst_archive);
                std::filesystem::remove(tempZip);
                return false;
            }
            sdUpdated = true;
        } else {
            if (mz_zip_writer_add_from_zip_reader(&dst_archive, &src_archive, i) == MZ_FALSE) {
                mz_zip_reader_end(&src_archive);
                mz_zip_writer_end(&dst_archive);
                std::filesystem::remove(tempZip);
                return false;
            }
        }
    }

    if (!sdUpdated) {
        if (mz_zip_writer_add_file(&dst_archive, "sdcard.img", cart.sdCardPath.c_str(), nullptr, 0,
                                   MZ_BEST_COMPRESSION) == MZ_FALSE) {
            mz_zip_reader_end(&src_archive);
            mz_zip_writer_end(&dst_archive);
            std::filesystem::remove(tempZip);
            return false;
        }
    }

    mz_zip_reader_end(&src_archive);
    if (mz_zip_writer_finalize_archive(&dst_archive) == MZ_FALSE) {
        mz_zip_writer_end(&dst_archive);
        std::filesystem::remove(tempZipPath);
        return false;
    }
    mz_zip_writer_end(&dst_archive);

    return ReplaceFileWithBackup(sourceZipPath, tempZipPath);
}

}  // namespace Core
