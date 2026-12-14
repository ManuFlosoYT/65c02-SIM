#include "Frontend/Control/SDUtils.h"

#include <filesystem>
#include <fstream>

#include "Frontend/Control/AppState.h"
#include "Hardware/Storage/FAT16Utils.h"

namespace Control {

bool IsSDCardEnabled(const AppState& state) {
    return state.backend != nullptr && state.backend->IsSDEnabled();
}

bool CreateFAT16Image(const std::string& path) {
    return Hardware::Storage::CreateFAT16Image(path);
}

bool MountFolder(AppState& state, const std::string& folderPath, bool allowDeletion) {
    if (!IsSDCardEnabled(state)) {
        return false;
    }
    return state.backend->GetSDCard().MountFolder(folderPath, allowDeletion);
}

bool CreateFAT16FromFolder(const std::string& folderPath, const std::string& outputPath) {
    return Hardware::Storage::CreateFAT16FromFolder(folderPath, outputPath);
}

bool CreateMountSentinel(const std::string& folderPath) {
    try {
        std::filesystem::path sentinelPath = std::filesystem::path(std::u8string(folderPath.begin(), folderPath.end())) / ".65C02_SIM_mount";
        std::ofstream sentinel(sentinelPath);
        return sentinel.good();
    } catch (...) {
        return false;
    }
}

}  // namespace Control
