#include "Frontend/PlatformBootstrap.h"

#include <atomic>
#include <string>

#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/Compiler/CompilerVFS.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/Control/AppUpdater.h"
#include "Frontend/Control/SDKDownloader.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/UpdateChecker.h"
#include "Hardware/Core/SymbolTable.h"

namespace Frontend {

void PlatformBootstrap::ConfigureHeadlessServices() {
    Control::SymbolTable::SetElfLoader(&CompilerFrontend::LoadELF);
}

void PlatformBootstrap::ConfigureGuiServices(Control::AppState& state,
                                             Control::RomCartridgeController& /*romController*/,
                                             Control::StorageScriptController& /*storageController*/) {
    ConfigureHeadlessServices();
    Control::SDKManager::CheckSDKStatus(state.sdk);
    UpdateChecker::CheckForUpdates(
        PROJECT_VERSION, [&state](bool available, const std::string& version, const std::string& assetSha256) {
            if (available) {
                const auto meta = Control::AppUpdater::BuildReleaseMetadata(version, assetSha256);
                state.update.latestVersionTag = meta.tag;
                state.update.expectedFilename = meta.filename;
                state.update.releasePageUrl = meta.releasePageUrl;
                state.update.downloadUrl = meta.downloadUrl;
                state.update.sha256Url = meta.sha256Url;
                state.update.expectedSha256 = meta.expectedSha256;
                state.update.replaceError.clear();
                if (meta.expectedSha256.empty()) {
                    Control::AppUpdater::FetchExpectedSha256Async(meta.sha256Url);
                }
                state.update.available.store(true, std::memory_order_release);
            }
        });
}

void PlatformBootstrap::ShutdownServices() {
    Control::AppUpdater::Cancel();
    Control::SDKDownloader::Cancel();
    UpdateChecker::Cancel();
    CompilerVFS::Cleanup();
}

}  // namespace Frontend
