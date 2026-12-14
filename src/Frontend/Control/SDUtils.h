#pragma once

#include <string>

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

[[nodiscard]] bool IsSDCardEnabled(const Backend::IEmulatorBackend* backend);
bool CreateFAT16Image(const std::string& path);
bool MountFolder(Backend::IEmulatorBackend* backend, const std::string& folderPath, bool allowDeletion = false);
bool CreateFAT16FromFolder(const std::string& folderPath, const std::string& outputPath);
bool CreateMountSentinel(const std::string& folderPath);

}  // namespace Control
