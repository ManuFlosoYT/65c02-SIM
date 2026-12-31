#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Logger.h"
#include "sdk_zip.h"

#include <miniz.h>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace Control {

namespace {

bool ExtractFromArchive(mz_zip_archive& zip_archive) {
    const fs::path sdkDir = SDKInstaller::GetSDKDir();
    fs::create_directories(sdkDir);

    int extractedCount = 0;
    const int fileCount = static_cast<int>(mz_zip_reader_get_num_files(&zip_archive));
    for (int i = 0; i < fileCount; ++i) {
        mz_zip_archive_file_stat fileStat;
        if (mz_zip_reader_file_stat(&zip_archive, static_cast<mz_uint>(i), &fileStat) == 0) {
            continue;
        }

        std::string filename = fileStat.m_filename;
        if (filename.starts_with("output/")) {
            filename = filename.substr(7);
        }
        if (filename.empty()) {
            continue;
        }

        const fs::path targetPath = sdkDir / filename;
        if (mz_zip_reader_is_file_a_directory(&zip_archive, static_cast<mz_uint>(i)) != 0) {
            fs::create_directories(targetPath);
            continue;
        }

        if (targetPath.has_parent_path()) {
            fs::create_directories(targetPath.parent_path());
        }

        if (mz_zip_reader_extract_to_file(&zip_archive, static_cast<mz_uint>(i), targetPath.string().c_str(), 0) == 0) {
            Core::Logger::Error("SDKManager: Failed to extract {}", targetPath.string());
        } else {
            if (targetPath.extension() == ".sh") {
                std::error_code ec;
                fs::permissions(targetPath,
                                fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                                fs::perm_options::add,
                                ec);
            }
            ++extractedCount;
        }
    }

    Core::Logger::Info("SDKManager: Extracted {} files to SDK/ directory", extractedCount);
    return extractedCount > 0;
}

}  // namespace

fs::path SDKInstaller::GetSDKDir() {
    return Frontend::Platform::GetAppDataDirectory() / "SDK";
}

bool SDKInstaller::IsInstalled() {
    std::error_code ec;
    return fs::exists(GetSDKDir(), ec);
}

fs::path SDKInstaller::FindLocalSDKArchive() {
    std::error_code ec;
    const fs::path exeDir = Frontend::Platform::GetExecutableDirectory();
    const std::array<fs::path, 4> candidates = {
        exeDir / Frontend::kSdkZipFilename,
        exeDir.parent_path() / "share" / Frontend::kAppDirName / Frontend::kSdkZipFilename,
        Frontend::Platform::GetAppDataDirectory() / Frontend::kSdkZipFilename,
        fs::current_path(ec) / Frontend::kSdkZipFilename,
    };

    for (const auto& candidate : candidates) {
        if (!candidate.empty() && fs::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }
    return {};
}

bool SDKInstaller::HasLocalSDKArchive() {
    return !GetSdkZipData().empty() || !FindLocalSDKArchive().empty();
}

void SDKInstaller::ExtractBundledSDK() {
    mz_zip_archive zip_archive;
    std::memset(&zip_archive, 0, sizeof(zip_archive));

    const auto sdkData = GetSdkZipData();
    if (!sdkData.empty()) {
        if (mz_zip_reader_init_mem(&zip_archive, sdkData.data(), sdkData.size(), 0) == 0) {
            Core::Logger::Error("SDKManager: Failed to initialize ZIP reader from bundled data");
            return;
        }
    } else if (const fs::path archivePath = FindLocalSDKArchive(); !archivePath.empty()) {
        if (mz_zip_reader_init_file(&zip_archive, archivePath.string().c_str(), 0) == 0) {
            Core::Logger::Error("SDKManager: Failed to open local SDK archive {}", archivePath.string());
            return;
        }
        Core::Logger::Info("SDKManager: Extracting local SDK archive from {}", archivePath.string());
    } else {
        Core::Logger::Warn("SDKManager: No bundled or local SDK.zip archive available to extract.");
        return;
    }

    const bool extracted = ExtractFromArchive(zip_archive);
    mz_zip_reader_end(&zip_archive);
    if (extracted) {
        WriteManifest();
    }
}

void SDKInstaller::DeleteSDK() {
    const fs::path sdkDir = GetSDKDir();
    std::error_code ec;
    if (fs::exists(sdkDir, ec)) {
        try {
            fs::remove_all(sdkDir);
            Core::Logger::Info("SDKManager: SDK folder deleted.");
        } catch (const std::exception& e) {
            Core::Logger::Error("SDKManager: Error deleting SDK folder: {}", e.what());
        }
    }
}

void SDKInstaller::WriteManifest() {
    try {
        nlohmann::json manifest;
        manifest["program_version"] = std::string(PROJECT_VERSION);
        std::ofstream ofs(GetSDKDir() / "manifest.json");
        if (ofs.is_open()) {
            ofs << manifest.dump(4);
        }
    } catch (...) {
        Core::Logger::Error("SDKManager: Failed to write manifest.json");
    }
}

std::string SDKInstaller::GetExtractedVersion() {
    try {
        const fs::path manifestPath = GetSDKDir() / "manifest.json";
        std::error_code ec;
        if (!fs::exists(manifestPath, ec)) {
            return "";
        }
        std::ifstream ifs(manifestPath);
        if (!ifs.is_open()) {
            return "";
        }
        nlohmann::json manifest = nlohmann::json::parse(ifs);
        return manifest.value("program_version", "");
    } catch (...) {
        return "";
    }
}

}  // namespace Control
