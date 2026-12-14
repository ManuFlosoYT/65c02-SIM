#pragma once

#include <filesystem>

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

class ConfigWatcher {
public:
    static void SetAutoReload(Backend::IEmulatorBackend* backend, bool enabled);
    [[nodiscard]] static bool CheckFileModified(const std::filesystem::path& path);
    static void UpdateFileTimestamp(const std::filesystem::path& path);
};

}  // namespace Control
