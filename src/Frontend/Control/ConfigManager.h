#pragma once

#include <filesystem>

namespace Control {

struct AppState;

class ConfigManager {
public:
    static void Init(AppState& state);
    static bool Load(AppState& state);
    static bool Save(const AppState& state);
    [[nodiscard]] static bool CheckAutoReload(AppState& state);
    [[nodiscard]] static std::filesystem::path GetConfigPath();
};

}  // namespace Control
