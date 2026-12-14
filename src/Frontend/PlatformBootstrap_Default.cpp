#include "Frontend/PlatformBootstrap.h"

#include <atomic>
#include <string>

#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/Compiler/CompilerVFS.h"
#include "Frontend/Control/AppState.h"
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
    UpdateChecker::CheckForUpdates(PROJECT_VERSION, [&state](bool available, const std::string& version) {
        if (available) {
            state.update.latestVersionTag = version;
            state.update.available.store(true, std::memory_order_release);
        }
    });
}

void PlatformBootstrap::ShutdownServices() {
    UpdateChecker::Cancel();
    CompilerVFS::Cleanup();
}

}  // namespace Frontend
