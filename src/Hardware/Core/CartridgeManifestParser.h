#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "Hardware/Core/Cartridge.h"

namespace Core {

class CartridgeManifestParser {
public:
    static void ParseMetadata(const nlohmann::json& manifestJson, Cartridge& outCartridge);
    static void ParseConfig(const nlohmann::json& manifestJson, Cartridge& outCartridge);
    static void ParseBus(const nlohmann::json& manifestJson, Cartridge& outCartridge);
    static void ValidateBusRequirements(const std::vector<DeviceConfig>& busDevices);
    static DeviceConfig ParseDeviceConfig(const nlohmann::json& devJson);
    static uint16_t ParseAddress(const nlohmann::json& jsonObj, const std::string& key);
    static std::optional<Hardware::SIDModel> ParseSIDModelJson(const nlohmann::json& jsonVal);
};

}  // namespace Core
