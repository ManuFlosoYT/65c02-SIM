#pragma once

#include <cstdint>
#include <expected>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Audio/SID.h"

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

struct EmulationState;
struct ROMState;

class CartridgeExporter {
public:
    [[nodiscard]] static nlohmann::json BuildBusJson(const Backend::IEmulatorBackend* backend);
    [[nodiscard]] static nlohmann::json GenerateManifest(const Backend::IEmulatorBackend* backend,
                                                         const EmulationState& emulation,
                                                         std::string_view name,
                                                         std::string_view author,
                                                         std::string_view description,
                                                         std::string_view version,
                                                         Hardware::SIDModel sidModel);

    static bool ExportCartridgeToFile(const Backend::IEmulatorBackend* backend,
                                      const ROMState& rom,
                                      const std::string& manifestStr,
                                      const std::string& outPath);

    [[nodiscard]] static std::expected<std::vector<uint8_t>, std::string> BuildCartridgeZipBytes(
        const Backend::IEmulatorBackend* backend,
        const ROMState& rom,
        const std::string& manifestStr);

    [[nodiscard]] static std::expected<std::string, std::string> BuildCartridgeShareUrl(
        const Backend::IEmulatorBackend* backend,
        const ROMState& rom,
        const std::string& manifestStr);
};

}  // namespace Control
