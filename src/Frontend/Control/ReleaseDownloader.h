#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>

namespace Control {

struct ReleaseMetadata {
    std::string filename;
    std::string tag;
    std::string releasePageUrl;
    std::string downloadUrl;
    std::string sha256Url;
    std::string expectedSha256;
};

struct ReleaseDownloadStatus {
    bool active = false;
    float progress = 0.0F;
    bool finished = false;
    bool success = false;
    std::filesystem::path downloadedPath;
    std::string error;
};

struct ReleaseDownloadOptions {
    std::string_view userAgent;
    std::string_view logTag;
    std::string_view artifactLabel;
    bool requireSha256 = true;
    bool useTempFileAndRename = false;
    int readTimeoutSec = 60;
};

[[nodiscard]] bool SplitHttpUrl(std::string_view url, std::string& outOrigin, std::string& outPath);
[[nodiscard]] std::string ParseSha256Hex(std::string_view body);
[[nodiscard]] bool IsValidSha256Hex(std::string_view value) noexcept;
void RemoveFileQuietly(const std::filesystem::path& path);
[[nodiscard]] ReleaseMetadata BuildGitHubReleaseMetadata(std::string_view tag,
                                                         std::string_view filename,
                                                         std::string_view expectedSha256);

class ReleaseDownloader {
public:
    explicit ReleaseDownloader(ReleaseDownloadOptions options);

    void FetchExpectedSha256Async(const std::string& sha256Url);
    [[nodiscard]] std::string GetFetchedSha256();
    [[nodiscard]] bool IsSha256FetchFinished();

    void StartDownload(const std::string& downloadUrl,
                       const std::string& expectedSha256,
                       const std::filesystem::path& destPath);
    [[nodiscard]] ReleaseDownloadStatus GetStatus();
    void ResetStatus();
    void Cancel();

private:
    struct CancelSession {
        std::atomic<bool> cancelled{false};
    };

    ReleaseDownloadOptions options_;
    std::mutex mutex_;
    ReleaseDownloadStatus status_;
    std::shared_ptr<CancelSession> downloadSession_;
    std::shared_ptr<CancelSession> sha256Session_;
    std::string fetchedSha256_;
    bool sha256FetchFinished_ = false;
};

}  // namespace Control
