#include "Frontend/PlatformBootstrap.h"

#include "Frontend/web/SharedUrlLoader.h"
#include "Frontend/web/WasmBridgeInternal.h"

namespace Frontend {

void PlatformBootstrap::ConfigureHeadlessServices() {}

void PlatformBootstrap::ConfigureGuiServices(Control::AppState& state,
                                             Control::RomCartridgeController& romController,
                                             Control::StorageScriptController& storageController) {
    SetWasmExportsAppState(&state);
    SharedUrlLoader::Init(&state, &romController, &storageController);
}

void PlatformBootstrap::ShutdownServices() {
    SetWasmExportsAppState(nullptr);
    SharedUrlLoader::Reset();
}

}  // namespace Frontend
