#pragma once

#include <functional>
#include <string>

#include "Frontend/Version.h"

namespace Frontend {

class UpdateChecker {
   public:
    using UpdateCallback = std::function<void(bool updateAvailable, const std::string& latestVersion)>;

    static void CheckForUpdates(const std::string& currentVersion, const UpdateCallback& callback);
    static void Cancel();

   private:
    static std::string FetchLatestReleaseTag();
};

}  // namespace Frontend
