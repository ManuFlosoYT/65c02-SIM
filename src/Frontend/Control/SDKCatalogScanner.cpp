#include "Frontend/Control/SDKCatalogScanner.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/UIModalState.h"
#include "Frontend/FrontendConstants.h"
#include "Hardware/Core/Logger.h"

namespace fs = std::filesystem;

namespace Control {

void SDKCatalogScanner::ScanExtractedSDK(SDKState& sdk, const fs::path& sdkDir) {
    sdk.roms.clear();
    sdk.midis.clear();
    sdk.vrams.clear();

    auto scanDir = [](const fs::path& dir, std::vector<std::string>& list) {
        std::error_code ec;
        if (!fs::exists(dir, ec)) {
            return;
        }
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && Frontend::IsCartridgeExtension(entry.path().extension().string())) {
                list.push_back(entry.path().filename().string());
            }
        }
        std::ranges::sort(list);
    };

    scanDir(sdkDir / "cartridge", sdk.roms);
    scanDir(sdkDir / "midi", sdk.midis);
    scanDir(sdkDir / "vram", sdk.vrams);

    if (sdk.roms.empty() && sdk.midis.empty() && sdk.vrams.empty()) {
        Core::Logger::Warn("SDKManager: No SDK resources found in SDK/ subfolders");
    } else {
        Core::Logger::Info("SDKManager: Found {} ROMs, {} MIDIs, {} VRAMs",
                           sdk.roms.size(), sdk.midis.size(), sdk.vrams.size());
    }

    sdk.loaded = !sdk.roms.empty() || !sdk.midis.empty() || !sdk.vrams.empty();
}

void SDKCatalogScanner::ScanExtractedSDK(SDKState& sdk) {
    ScanExtractedSDK(sdk, SDKInstaller::GetSDKDir());
}

}  // namespace Control
