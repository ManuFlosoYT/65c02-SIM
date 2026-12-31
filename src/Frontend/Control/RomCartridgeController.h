#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Frontend/Control/UIModalState.h"

namespace Control {

struct AppState;
class BackendLifecycleController;

class RomCartridgeController {
public:
    RomCartridgeController(AppState& state, BackendLifecycleController& lifecycle) noexcept;

    void EnsureStartedWithInitialRom();
    bool LoadRomOrCartridge(const std::string& path,
                            const std::vector<uint8_t>& data = {},
                            bool showLoadedPopup = false,
                            bool showErrorPopup = false);

    void ExecuteReset();
    void ExecuteEjectCartridge();
    void EjectCurrentRom();
    [[nodiscard]] bool ShouldPromptCartridgeSDSave() const;
    void PromptOrExecuteCartridgeAction(PendingCartridgeAction action);
    void ConfirmCartridgeAction(bool saveChanges);

private:
    void DispatchCartridgeAction(PendingCartridgeAction action);

    AppState& state_;
    BackendLifecycleController& lifecycle_;
};

}  // namespace Control
