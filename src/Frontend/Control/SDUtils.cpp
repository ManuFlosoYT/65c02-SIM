#include "Frontend/Control/SDUtils.h"

#include <filesystem>
#include <fstream>

#include "Backend/IEmulatorBackend.h"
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

bool CreateFAT16FromFolder(const std::string& folderPath, const std::string& outputPath) {
    return Hardware::Storage::CreateFAT16FromFolder(folderPath, outputPath);
}

bool CreateMountSentinel(const std::string& folderPath) {
    try {
        std::filesystem::path sentinelPath =
            std::filesystem::path(std::u8string(folderPath.begin(), folderPath.end())) / ".65C02_SIM_mount";
        std::ofstream sentinel(sentinelPath);
        return sentinel.good();
    } catch (...) {
        return false;
    }
}

}  // namespace Control
