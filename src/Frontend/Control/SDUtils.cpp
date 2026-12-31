#include "Frontend/Control/SDUtils.h"

#include <filesystem>
#include <fstream>

#include "Backend/IEmulatorBackend.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Storage/FAT16Utils.h"

namespace Control {

bool IsSDCardEnabled(const Backend::IEmulatorBackend* backend) {
    return backend != nullptr && backend->IsSDEnabled();
}

bool CreateFAT16Image(const std::string& path) {
    return Hardware::Storage::CreateFAT16Image(path);
}

bool MountFolder(Backend::IEmulatorBackend* backend, const std::string& folderPath, bool allowDeletion) {
    if (!IsSDCardEnabled(backend)) {
        return false;
    }
    return backend->GetSDCard().MountFolder(folderPath, allowDeletion);
}

bool CreateMountSentinel(const std::string& folderPath) {
    try {
        std::filesystem::path sentinelPath =
            std::filesystem::path(std::u8string(folderPath.begin(), folderPath.end())) / Hardware::kSdMountSentinel;
        std::ofstream sentinel(sentinelPath);
        return sentinel.good();
    } catch (...) {
        return false;
    }
}

}  // namespace Control
