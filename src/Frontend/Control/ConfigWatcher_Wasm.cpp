#include "Frontend/Control/ConfigWatcher.h"

namespace Control {

void ConfigWatcher::SetAutoReload(Backend::IEmulatorBackend* /*backend*/, bool /*enabled*/) {}
bool ConfigWatcher::CheckFileModified(const std::filesystem::path& /*path*/) { return false; }
void ConfigWatcher::UpdateFileTimestamp(const std::filesystem::path& /*path*/) {}

}  // namespace Control
