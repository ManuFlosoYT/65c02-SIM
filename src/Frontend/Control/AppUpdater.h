#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace Control {

struct AppDownloadStatus {
    bool active = false;
    float progress = 0.0F;
    bool finished = false;
    bool success = false;
    std::filesystem::path downloadedPath;
    std::string error;
};

struct AppReleaseMetadata {
    std::string filename;
    std::string tag;
    std::string releasePageUrl;
    std::string downloadUrl;
    std::string sha256Url;
    std::string expectedSha256;
};

class AppUpdater {
public:
    static AppReleaseMetadata BuildReleaseMetadata(std::string_view latestTag,
                                                   std::string_view apiSha256);

    static void FetchExpectedSha256Async(const std::string& sha256Url);
    static std::string GetFetchedSha256();
    static bool IsSha256FetchFinished();

    static void StartDownload(const std::string& downloadUrl,
                              const std::string& expectedSha256,
                              const std::filesystem::path& destPath);
    static AppDownloadStatus GetStatus();
    static void ResetStatus();
    static void Cancel();
};

}  // namespace Control
