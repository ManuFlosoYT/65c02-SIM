#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace Control {

struct SDKDownloadStatus {
    bool active = false;
    float progress = 0.0F;
    bool finished = false;
    bool success = false;
    std::string error;
};

struct SDKReleaseMetadata {
    std::string filename = "SDK.zip";
    std::string tag;
    std::string releasePageUrl;
    std::string downloadUrl;
    std::string sha256Url;
    std::string expectedSha256;
};

class SDKDownloader {
public:
    static SDKReleaseMetadata BuildReleaseMetadata(std::string_view projectVersion,
                                                   std::string_view embeddedExpectedSha256);

    static void FetchExpectedSha256Async(const std::string& sha256Url);
    static std::string GetFetchedSha256();
    static bool IsSha256FetchFinished();

    static void StartDownload(const std::string& downloadUrl,
                              const std::string& expectedSha256,
                              const std::filesystem::path& destZipPath);
    static SDKDownloadStatus GetStatus();
    static void ResetStatus();
    static void Cancel();
};

}  // namespace Control
