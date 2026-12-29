#include "Frontend/Control/SDKManager.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <span>
#include <string_view>
#include <unordered_set>

#include "Frontend/Compiler/CompilerVFS.h"
#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/SDKCatalogScanner.h"
#include "Frontend/Control/SDKDownloader.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/UIModalState.h"
#include "Hardware/Core/Logger.h"

namespace Control {

namespace {

std::array<std::filesystem::path, 6> BuildLibSearchDirs(const std::filesystem::path& sdkDir,
                                                        std::string_view relativeSubdir) {
    return {
        std::filesystem::path("sdk") / relativeSubdir,
        std::filesystem::path("SDK/sdk") / relativeSubdir,
        sdkDir / "sdk" / relativeSubdir,
        std::filesystem::path("output/SDK/sdk") / relativeSubdir,
        std::filesystem::path("../sdk") / relativeSubdir,
        std::filesystem::path("../../sdk") / relativeSubdir,
    };
}

void AppendHeadersFromDirs(const std::array<std::filesystem::path, 6>& dirs,
                           const std::span<const char* const> fallbacks,
                           std::unordered_set<std::string>& seen,
                           std::vector<std::string>& outLibs) {
    bool scannedAny = false;
    std::error_code ec;
    for (const auto& dirPath : dirs) {
        if (!std::filesystem::exists(dirPath, ec) || !std::filesystem::is_directory(dirPath, ec)) {
            continue;
        }
        std::vector<std::string> files;
        for (const auto& entry : std::filesystem::directory_iterator(dirPath, ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".h") {
                files.push_back(entry.path().filename().string());
            }
        }
        if (files.empty()) {
            continue;
        }
        scannedAny = true;
        std::ranges::sort(files);
        for (const auto& file : files) {
            if (seen.insert(file).second) {
                outLibs.push_back(file);
            }
        }
    }

    if (!scannedAny) {
        for (const char* lib : fallbacks) {
            if (seen.emplace(lib).second) {
                outLibs.emplace_back(lib);
            }
        }
    }
}

void PrepareSDKPrompt(SDKState& sdk, SDKPromptMode mode) {
    const auto meta = SDKDownloader::BuildReleaseMetadata(PROJECT_VERSION, SDK_ZIP_EXPECTED_SHA256);
    sdk.expectedFilename = meta.filename;
    sdk.releaseTag = meta.tag;
    sdk.releasePageUrl = meta.releasePageUrl;
    sdk.downloadUrl = meta.downloadUrl;
    sdk.expectedSha256 = meta.expectedSha256;
    sdk.promptMode = mode;
    sdk.showUpdatePopup = true;

    if (sdk.expectedSha256.empty() && !sdk.sha256FetchStarted) {
        sdk.sha256FetchStarted = true;
        SDKDownloader::FetchExpectedSha256Async(meta.sha256Url);
    }
}

}  // namespace

void SDKManager::CheckSDKStatus(SDKState& sdk) {
    if (!SDKInstaller::IsInstalled()) {
        if (SDKInstaller::HasLocalSDKArchive()) {
            Core::Logger::Info("SDKManager: SDK folder missing. Performing initial extraction...");
            SDKInstaller::ExtractBundledSDK();
            SDKCatalogScanner::ScanExtractedSDK(sdk);
        } else if (!sdk.ignoreMissingPermanently) {
            Core::Logger::Info("SDKManager: SDK folder and archive missing. Queuing download prompt...");
            PrepareSDKPrompt(sdk, SDKPromptMode::Missing);
        }
        return;
    }

    const std::string extractedVersion = SDKInstaller::GetExtractedVersion();
    const std::string currentVersion = std::string(PROJECT_VERSION);

    if (extractedVersion.empty() || extractedVersion != currentVersion) {
        sdk.extractedVersion = extractedVersion;
        if (!sdk.ignoreOutdatedPermanently) {
            Core::Logger::Info("SDKManager: SDK version mismatch (Extracted: {}, Current: {}). Queuing update popup...",
                               extractedVersion.empty() ? "None" : extractedVersion,
                               currentVersion);
            PrepareSDKPrompt(sdk, SDKPromptMode::Outdated);
        } else {
            Core::Logger::Info("SDKManager: SDK version mismatch ignored permanently; scanning existing SDK.");
            SDKCatalogScanner::ScanExtractedSDK(sdk);
        }
    } else {
        Core::Logger::Info("SDKManager: SDK is up to date (Version: {})", currentVersion);
        SDKCatalogScanner::ScanExtractedSDK(sdk);
    }
}

void SDKManager::ReinstallSDK(SDKState& sdk) {
    DeleteSDK();
    ExtractBundledSDK();
    ScanExtractedSDK(sdk);
}

void SDKManager::ExtractBundledSDK() {
    SDKInstaller::ExtractBundledSDK();
}

void SDKManager::DeleteSDK() {
    SDKInstaller::DeleteSDK();
}

void SDKManager::ScanExtractedSDK(SDKState& sdk) {
    SDKCatalogScanner::ScanExtractedSDK(sdk);
}

bool SDKManager::LoadWebCatalogJson(SDKState& /*sdk*/, std::span<const uint8_t> /*jsonBytes*/) {
    return false;
}

std::string SDKManager::ResolveLibPath(const std::string& lib) {
    const std::filesystem::path sdkDir = SDKInstaller::GetSDKDir();
    std::error_code ec;
    for (const auto& sub : {"microdos/Libs", "src/Libs"}) {
        for (const auto& dir : BuildLibSearchDirs(sdkDir, sub)) {
            const std::filesystem::path path = dir / lib;
            if (std::filesystem::exists(path, ec)) {
                return path.string();
            }
        }
    }
    const std::string vfsDir = CompilerVFS::GetTempDir();
    if (!vfsDir.empty()) {
        const std::string vfsPath = vfsDir + "/include/Libs/" + lib;
        if (std::filesystem::exists(vfsPath, ec)) {
            return vfsPath;
        }
    }
    return {};
}

std::vector<std::string> SDKManager::GetAvailableLibraries(IDEMode mode) {
    std::vector<std::string> libs;
    std::unordered_set<std::string> seen;
    const std::filesystem::path sdkDir = SDKInstaller::GetSDKDir();

    if (mode == IDEMode::MicroDOS) {
        static constexpr std::array<const char*, 3> microdosFallback = {"app-bios.h", "System.h", "tui.h"};
        AppendHeadersFromDirs(BuildLibSearchDirs(sdkDir, "microdos/Libs"), microdosFallback, seen, libs);
    }

    static constexpr std::array<const char*, 9> standardFallback = {
        "BIOS.h", "GPU.h", "GPUDoubleBuffer.h", "LCD.h", "Mouse.h", "NET.h", "SD.h", "SID.h", "VIA.h"
    };
    AppendHeadersFromDirs(BuildLibSearchDirs(sdkDir, "src/Libs"), standardFallback, seen, libs);
    return libs;
}

}  // namespace Control
