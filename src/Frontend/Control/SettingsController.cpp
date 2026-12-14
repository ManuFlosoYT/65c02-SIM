#include "Frontend/Control/SettingsController.h"

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/CartridgeExporter.h"
#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/ConfigPlatform.h"
#include "Frontend/Control/SessionController.h"

namespace Control {

SettingsController::SettingsController(AppState& state, SessionController& session) noexcept
    : state_(state), session_(session) {
    CaptureSavedSnapshot();
}

void SettingsController::CaptureSavedSnapshot() noexcept {
    lastSavedEmulation_ = state_.emulation;
    lastSavedCrt_ = state_.crt;
    hasSnapshot_ = true;
}

void SettingsController::MutateSDCardSafely(const std::function<void(Hardware::SDCard&)>& fn) {
    if (!state_.backend) {
        return;
    }
    const bool wasRunning = !state_.backend->IsPaused();
    state_.backend->Pause();
    state_.backend->WaitUntilSafeToMutate();
    fn(state_.backend->GetSDCard());
    if (wasRunning) {
        state_.backend->Resume();
    }
}

void SettingsController::ApplyToBackend() {
    if (!state_.backend) {
        return;
    }
    const bool cycleOverridden = state_.backend->GetCartridge().config.cycleAccurate.has_value();
    if (!cycleOverridden) {
        state_.backend->SetCycleAccurate(state_.emulation.cycleAccurate);
    }
    ConfigPlatform::SetAutoReload(state_.backend.get(), state_.emulation.autoReload);
    MutateSDCardSafely([this](Hardware::SDCard& sd) {
        sd.SetReadLatencyEnabled(state_.emulation.sdLatencyEnabled);
    });
    state_.backend->GetRAM().SetPowerOnPattern(state_.emulation.ramPowerOnPattern);
    state_.backend->SetRasterBeamSlowMotion(state_.crt.rasterBeam);
}

void SettingsController::LoadDefaults() {
    const bool cycleOverridden = state_.backend ? state_.backend->GetCartridge().config.cycleAccurate.has_value() : false;
    if (!cycleOverridden) {
        state_.emulation.cycleAccurate = true;
        if (state_.backend) {
            state_.backend->SetCycleAccurate(true);
        }
    }
    state_.emulation.forceLoadSaveState = false;
    state_.emulation.autoReload = true;
    ConfigPlatform::SetAutoReload(state_.backend.get(), true);
    state_.emulation.sdLatencyEnabled = false;
    if (state_.backend) {
        MutateSDCardSafely([](Hardware::SDCard& sd) { sd.SetReadLatencyEnabled(false); });
        state_.backend->GetRAM().SetPowerOnPattern(false);
    }
    state_.emulation.ramPowerOnPattern = false;
    state_.emulation.sidPhaseTrigger = true;
    state_.emulation.sidADSRWarning = false;
    state_.emulation.vramPixelInspector = false;

    state_.crt = CRTParams{};
    if (state_.backend) {
        state_.backend->SetRasterBeamSlowMotion(false);
    }
    ConfigManager::Save(state_);
    CaptureSavedSnapshot();
}

bool SettingsController::SaveIfDirty() {
    if (hasSnapshot_ &&
        state_.emulation.PersistentSettingsEqual(lastSavedEmulation_) &&
        state_.crt == lastSavedCrt_) {
        return false;
    }
    const bool saved = ConfigManager::Save(state_);
    if (saved) {
        CaptureSavedSnapshot();
    }
    return saved;
}

nlohmann::json SettingsController::BuildCartridgeManifest(std::string_view name,
                                                          std::string_view author,
                                                          std::string_view description,
                                                          std::string_view version,
                                                          int sidModel) const {
    return CartridgeExporter::GenerateManifest(state_, name, author, description, version, sidModel);
}

bool SettingsController::ExportCartridgeToFile(const std::string& manifestStr, const std::string& outPath) const {
    return CartridgeExporter::ExportCartridgeToFile(state_, manifestStr, outPath);
}

std::expected<std::string, std::string> SettingsController::BuildCartridgeShareUrl(
    const std::string& manifestStr) const {
    return CartridgeExporter::BuildCartridgeShareUrl(state_, manifestStr);
}

}  // namespace Control
