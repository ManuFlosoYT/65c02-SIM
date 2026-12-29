#include "Frontend/UpdateChecker.h"

namespace Frontend {

void UpdateChecker::CheckForUpdates(const std::string& /*currentVersion*/, const UpdateCallback& /*callback*/) {}
void UpdateChecker::Cancel() {}
UpdateChecker::LatestReleaseInfo UpdateChecker::FetchLatestRelease() { return {}; }

}  // namespace Frontend
