#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <nlohmann/json.hpp>
#include "Hardware/Core/Cartridge.h"

namespace Core {

class CartridgeLoader {
public:
    static bool Load(const std::string& path, Cartridge& outCartridge, std::string& errorMsg);
    static bool LoadFromMemory(std::span<const uint8_t> data, Cartridge& outCartridge, std::string& errorMsg);
    static bool LoadFromMemory(const uint8_t* data, size_t size, Cartridge& outCartridge, std::string& errorMsg);
    static bool SaveSDToZip(const Cartridge& cart);

    static void ParseConfig(const nlohmann::json& manifestJson, Cartridge& outCartridge);
    static void ParseBus(const nlohmann::json& manifestJson, Cartridge& outCartridge);
};

} // namespace Core
