#pragma once

#include <filesystem>

namespace Control {

struct CRTParams;
struct EmulationState;

class ConfigManager {
public:
    static void Init(EmulationState& emulation, CRTParams& crt);
    static bool Load(EmulationState& emulation, CRTParams& crt);
    static bool Save(const EmulationState& emulation, const CRTParams& crt);
    [[nodiscard]] static bool CheckAutoReload(EmulationState& emulation, CRTParams& crt);
    [[nodiscard]] static std::filesystem::path GetConfigPath();
};

}  // namespace Control
