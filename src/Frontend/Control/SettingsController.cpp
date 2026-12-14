#include "Frontend/Control/SettingsController.h"

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/ConfigWatcher.h"
#include "Frontend/Control/StorageScriptController.h"

namespace Control {

SettingsController::SettingsController(AppState& state, StorageScriptController& storage) noexcept
    : state_(state), storage_(storage) {
    CaptureSavedSnapshot();
}

void SettingsController::CaptureSavedSnapshot() noexcept {
    lastSavedEmulation_ = state_.emulation;
    lastSavedCrt_ = state_.crt;
    hasSnapshot_ = true;
}

void SettingsController::ApplyToBackend() {
    if (!state_.backend) {
        return;
    }
    const bool cycleOverridden = state_.backend->GetCartridge().config.cycleAccurate.has_value();
    if (!cycleOverridden) {
        state_.backend->SetCycleAccurate(state_.emulation.cycleAccurate);
    }
    ConfigWatcher::SetAutoReload(state_.backend.get(), state_.emulation.autoReload);
    storage_.MutateSDCardSafely([this](Hardware::SDCard& sd) {
        sd.SetReadLatencyEnabled(state_.emulation.sdLatencyEnabled);
    });
    state_.backend->GetRAM().SetPowerOnPattern(state_.emulation.ramPowerOnPattern);
    state_.backend->SetRasterBeamSlowMotion(state_.crt.rasterBeam);
}

void SettingsController::SetCycleAccurate(bool enabled) {
    state_.emulation.cycleAccurate = enabled;
    if (state_.backend) {
        state_.backend->SetCycleAccurate(enabled);
    }
}

void SettingsController::SetAutoReload(bool enabled) {
    state_.emulation.autoReload = enabled;
    ConfigWatcher::SetAutoReload(state_.backend.get(), enabled);
}

void SettingsController::SetSDLatencyEnabled(bool enabled) {
    state_.emulation.sdLatencyEnabled = enabled;
    if (state_.backend) {
        storage_.MutateSDCardSafely([enabled](Hardware::SDCard& sd) { sd.SetReadLatencyEnabled(enabled); });
    }
}

void SettingsController::SetRamPowerOnPattern(bool enabled) {
    state_.emulation.ramPowerOnPattern = enabled;
    if (state_.backend) {
        state_.backend->GetRAM().SetPowerOnPattern(enabled);
    }
}

void SettingsController::SetRasterBeamSlowMotion(bool enabled) {
    state_.crt.rasterBeam = enabled;
    if (state_.backend) {
        state_.backend->SetRasterBeamSlowMotion(enabled);
    }
}

void SettingsController::SetAllCRTFilters(bool enabled) {
    state_.crt.SetAll(enabled);
}

void SettingsController::LoadDefaults() {
    const bool cycleOverridden = state_.backend ? state_.backend->GetCartridge().config.cycleAccurate.has_value() : false;
    if (!cycleOverridden) {
        SetCycleAccurate(true);
    }
    state_.emulation.forceLoadSaveState = false;
    SetAutoReload(true);
    SetSDLatencyEnabled(false);
    SetRamPowerOnPattern(false);
    state_.emulation.sidPhaseTrigger = true;
    state_.emulation.sidADSRWarning = false;
    state_.emulation.vramPixelInspector = false;

    state_.crt = CRTParams{};
    SetRasterBeamSlowMotion(false);
    ConfigManager::Save(state_.emulation, state_.crt);
    CaptureSavedSnapshot();
}

bool SettingsController::SaveIfDirty() {
    if (hasSnapshot_ &&
        state_.emulation.PersistentSettingsEqual(lastSavedEmulation_) &&
        state_.crt == lastSavedCrt_) {
        return false;
    }
    const bool saved = ConfigManager::Save(state_.emulation, state_.crt);
    if (saved) {
        CaptureSavedSnapshot();
    }
    return saved;
}

}  // namespace Control
