#include "Frontend/Control/AppUpdater.h"

#include "Frontend/Control/ReleaseDownloader.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace Control {

namespace {

ReleaseDownloader& GetDownloader() {
    static ReleaseDownloader downloader(ReleaseDownloadOptions{
        .userAgent = "65c02-SIM-AppUpdater",
        .logTag = "AppUpdater",
        .artifactLabel = "update",
        .requireSha256 = true,
        .useTempFileAndRename = false,
        .readTimeoutSec = 120,
    });
    return downloader;
}

}  // namespace

AppReleaseMetadata AppUpdater::BuildReleaseMetadata(std::string_view latestTag,
                                                    std::string_view apiSha256) {
    const std::string filename = Frontend::Platform::AppendExecutableExtension(Frontend::kBinaryName);
    const ReleaseMetadata meta = BuildGitHubReleaseMetadata(latestTag, filename, apiSha256);
    return AppReleaseMetadata{
        .filename = meta.filename,
        .tag = meta.tag,
        .releasePageUrl = meta.releasePageUrl,
        .downloadUrl = meta.downloadUrl,
        .sha256Url = meta.sha256Url,
        .expectedSha256 = meta.expectedSha256,
    };
}

void AppUpdater::FetchExpectedSha256Async(const std::string& sha256Url) {
    GetDownloader().FetchExpectedSha256Async(sha256Url);
}

std::string AppUpdater::GetFetchedSha256() {
    return GetDownloader().GetFetchedSha256();
}

bool AppUpdater::IsSha256FetchFinished() {
    return GetDownloader().IsSha256FetchFinished();
}

void AppUpdater::StartDownload(const std::string& downloadUrl,
                               const std::string& expectedSha256,
                               const std::filesystem::path& destPath) {
    GetDownloader().StartDownload(downloadUrl, expectedSha256, destPath);
}

AppDownloadStatus AppUpdater::GetStatus() {
    const ReleaseDownloadStatus status = GetDownloader().GetStatus();
    return AppDownloadStatus{
        .active = status.active,
        .progress = status.progress,
        .finished = status.finished,
        .success = status.success,
        .downloadedPath = status.downloadedPath,
        .error = status.error,
    };
}

void AppUpdater::ResetStatus() {
    GetDownloader().ResetStatus();
}

void AppUpdater::Cancel() {
    GetDownloader().Cancel();
}

}  // namespace Control
