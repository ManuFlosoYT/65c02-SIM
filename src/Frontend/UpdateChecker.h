#pragma once

#include <functional>
#include <string>

#include "Frontend/Version.h"

namespace Frontend {

class UpdateChecker {
   public:
    struct LatestReleaseInfo {
        std::string tag;
        std::string assetSha256;
    };

    using UpdateCallback =
        std::function<void(bool updateAvailable, const std::string& latestVersion, const std::string& assetSha256)>;

    static void CheckForUpdates(const std::string& currentVersion, const UpdateCallback& callback);
    static void Cancel();

   private:
    static LatestReleaseInfo FetchLatestRelease();
};

}  // namespace Frontend
