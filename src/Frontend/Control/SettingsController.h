#pragma once

#include <expected>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/EmulationState.h"

namespace Hardware {
class SDCard;
}

namespace Control {

struct AppState;
class SessionController;

class SettingsController {
public:
    SettingsController(AppState& state, SessionController& session) noexcept;

    void LoadDefaults();
    void ApplyToBackend();
    bool SaveIfDirty();
    void CaptureSavedSnapshot() noexcept;

    void MutateSDCardSafely(const std::function<void(Hardware::SDCard&)>& fn);

    [[nodiscard]] nlohmann::json BuildCartridgeManifest(std::string_view name,
                                                          std::string_view author,
                                                          std::string_view description,
                                                          std::string_view version,
                                                          int sidModel) const;

    bool ExportCartridgeToFile(const std::string& manifestStr, const std::string& outPath) const;

    [[nodiscard]] std::expected<std::string, std::string> BuildCartridgeShareUrl(
        const std::string& manifestStr) const;

    [[nodiscard]] AppState& State() noexcept { return state_; }

private:
    AppState& state_;
    SessionController& session_;
    EmulationState lastSavedEmulation_{};
    CRTParams lastSavedCrt_{};
    bool hasSnapshot_ = false;
};

}  // namespace Control
