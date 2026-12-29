#include "Frontend/Control/AppUpdater.h"

namespace Control {

AppReleaseMetadata AppUpdater::BuildReleaseMetadata(std::string_view /*latestTag*/,
                                                    std::string_view /*apiSha256*/) {
    return {};
}

void AppUpdater::FetchExpectedSha256Async(const std::string& /*sha256Url*/) {}

std::string AppUpdater::GetFetchedSha256() {
    return {};
}

bool AppUpdater::IsSha256FetchFinished() {
    return true;
}

void AppUpdater::StartDownload(const std::string& /*downloadUrl*/,
                               const std::string& /*expectedSha256*/,
                               const std::filesystem::path& /*destPath*/) {}

AppDownloadStatus AppUpdater::GetStatus() {
    return {};
}

void AppUpdater::ResetStatus() {}

void AppUpdater::Cancel() {}

}  // namespace Control
