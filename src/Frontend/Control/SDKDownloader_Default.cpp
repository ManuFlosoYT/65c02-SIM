#include "Frontend/Control/SDKDownloader.h"

#include <string>
#include <string_view>

#include "Frontend/Control/ReleaseDownloader.h"
#include "Frontend/FrontendConstants.h"
#include "Hardware/Core/ByteUtils.h"

namespace Control {

namespace {

ReleaseDownloader& GetDownloader() {
    static ReleaseDownloader downloader(ReleaseDownloadOptions{
        .userAgent = "65c02-SIM-SDKDownloader",
        .logTag = "SDKDownloader",
        .artifactLabel = Frontend::kSdkZipFilename,
        .requireSha256 = false,
        .useTempFileAndRename = true,
        .readTimeoutSec = 60,
    });
    return downloader;
}

std::string ExtractCleanReleaseTag(std::string_view projectVersion) {
    std::string_view v = Hardware::ByteUtils::TrimAscii(projectVersion);
    if (!v.empty() && (v.front() == 'v' || v.front() == 'V')) {
        v.remove_prefix(1);
    }

    size_t len = 0;
    while (len < v.size() && ((v[len] >= '0' && v[len] <= '9') || v[len] == '.')) {
        ++len;
    }
    std::string_view core = v.substr(0, len);
    while (!core.empty() && core.back() == '.') {
        core.remove_suffix(1);
    }
    if (core.empty() || core.find('.') == std::string_view::npos || core.find("..") != std::string_view::npos ||
        core.front() == '.') {
        return {};
    }
    if (core == "0.0" || core == "0.0.0") {
        return {};
    }
    return "v" + std::string(core);
}

}  // namespace

SDKReleaseMetadata SDKDownloader::BuildReleaseMetadata(std::string_view projectVersion,
                                                       std::string_view embeddedExpectedSha256) {
    const ReleaseMetadata meta = BuildGitHubReleaseMetadata(
        ExtractCleanReleaseTag(projectVersion), Frontend::kSdkZipFilename, embeddedExpectedSha256);
    return SDKReleaseMetadata{
        .filename = meta.filename,
        .tag = meta.tag,
        .releasePageUrl = meta.releasePageUrl,
        .downloadUrl = meta.downloadUrl,
        .sha256Url = meta.sha256Url,
        .expectedSha256 = meta.expectedSha256,
    };
}

void SDKDownloader::FetchExpectedSha256Async(const std::string& sha256Url) {
    GetDownloader().FetchExpectedSha256Async(sha256Url);
}

std::string SDKDownloader::GetFetchedSha256() {
    return GetDownloader().GetFetchedSha256();
}

bool SDKDownloader::IsSha256FetchFinished() {
    return GetDownloader().IsSha256FetchFinished();
}

void SDKDownloader::StartDownload(const std::string& downloadUrl,
                                  const std::string& expectedSha256,
                                  const std::filesystem::path& destZipPath) {
    GetDownloader().StartDownload(downloadUrl, expectedSha256, destZipPath);
}

SDKDownloadStatus SDKDownloader::GetStatus() {
    const ReleaseDownloadStatus status = GetDownloader().GetStatus();
    return SDKDownloadStatus{
        .active = status.active,
        .progress = status.progress,
        .finished = status.finished,
        .success = status.success,
        .error = status.error,
    };
}

void SDKDownloader::ResetStatus() {
    GetDownloader().ResetStatus();
}

void SDKDownloader::Cancel() {
    GetDownloader().Cancel();
}

}  // namespace Control
