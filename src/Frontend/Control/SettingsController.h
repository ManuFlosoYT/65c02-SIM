#pragma once

#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/EmulationState.h"

namespace Control {

struct AppState;
class StorageScriptController;

class SettingsController {
public:
    SettingsController(AppState& state, StorageScriptController& storage) noexcept;

    void LoadDefaults();
    void ApplyToBackend();
    bool SaveIfDirty();
    void CaptureSavedSnapshot() noexcept;

    void SetCycleAccurate(bool enabled);
    void SetAutoReload(bool enabled);
    void SetSDLatencyEnabled(bool enabled);
    void SetRamPowerOnPattern(bool enabled);
    void SetRasterBeamSlowMotion(bool enabled);
    void SetAllCRTFilters(bool enabled);

private:
    AppState& state_;
    StorageScriptController& storage_;
    EmulationState lastSavedEmulation_{};
    CRTParams lastSavedCrt_{};
    bool hasSnapshot_ = false;
};

}  // namespace Control
