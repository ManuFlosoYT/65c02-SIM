#include "Frontend/Control/SDKDownloader.h"

namespace Control {

SDKReleaseMetadata SDKDownloader::BuildReleaseMetadata(std::string_view /*projectVersion*/,
                                                       std::string_view /*embeddedExpectedSha256*/) {
    return {};
}

void SDKDownloader::FetchExpectedSha256Async(const std::string& /*sha256Url*/) {}

std::string SDKDownloader::GetFetchedSha256() {
    return {};
}

bool SDKDownloader::IsSha256FetchFinished() {
    return true;
}

void SDKDownloader::StartDownload(const std::string& /*downloadUrl*/,
                                  const std::string& /*expectedSha256*/,
                                  const std::filesystem::path& /*destZipPath*/) {}

SDKDownloadStatus SDKDownloader::GetStatus() {
    return {};
}

void SDKDownloader::ResetStatus() {}

void SDKDownloader::Cancel() {}

}  // namespace Control
