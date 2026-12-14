#pragma once

#include <string>

namespace Control {

struct AppState;

[[nodiscard]] bool IsSDCardEnabled(const AppState& state);
bool CreateFAT16Image(const std::string& path);
bool MountFolder(AppState& state, const std::string& folderPath, bool allowDeletion = false);
bool CreateFAT16FromFolder(const std::string& folderPath, const std::string& outputPath);
bool CreateMountSentinel(const std::string& folderPath);

}  // namespace Control
