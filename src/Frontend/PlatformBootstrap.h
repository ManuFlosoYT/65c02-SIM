#pragma once

namespace Control {
struct AppState;
class RomCartridgeController;
class StorageScriptController;
}  // namespace Control

namespace Frontend {

class PlatformBootstrap {
public:
    static void ConfigureHeadlessServices();
    static void ConfigureGuiServices(Control::AppState& state,
                                     Control::RomCartridgeController& romController,
                                     Control::StorageScriptController& storageController);
    static void ShutdownServices();
};

}  // namespace Frontend
