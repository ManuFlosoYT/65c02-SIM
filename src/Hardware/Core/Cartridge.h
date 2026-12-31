#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <optional>
#include "Hardware/Audio/SID.h"
#include "Hardware/Core/MemoryMap.h"

namespace Core {

struct CartridgeDeviceSpec {
    std::string_view name;
    uint16_t maxSize;
    bool isMemory;
};

inline constexpr std::array<CartridgeDeviceSpec, 10> kSupportedCartridgeDevices{{
    {"RAM", 0xFFFFU, true},
    {"ROM", 0xFFFFU, true},
    {"ACIA", 0x0004U, false},
    {"VIA", 0x0010U, false},
    {"SID", 0x0020U, false},
    {"ESP8266", 0x0004U, false},
    {"GPU", 0x2000U, false},
    {"microDOS-GPU", 0x2000U, false},
    {"LCD", 0x0000U, false},
    {"SD Card", 0x0004U, false},
}};

[[nodiscard]] inline constexpr const CartridgeDeviceSpec* FindCartridgeDeviceSpec(std::string_view name) noexcept {
    for (const auto& spec : kSupportedCartridgeDevices) {
        if (spec.name == name) {
            return &spec;
        }
    }
    return nullptr;
}

struct CartridgeMetadata {
    std::string name;
    std::string author;
    std::string description;
    std::string version;
};

struct CartridgeConfig {
    std::optional<int> targetIPS;
    std::optional<bool> gpuEnabled;
    std::optional<bool> cycleAccurate;
    std::optional<bool> sidEnabled;
    std::optional<bool> espEnabled;
    std::optional<bool> sdEnabled;
    std::optional<Hardware::SIDModel> sidModel;
};

struct DeviceConfig {
    std::string name;
    uint16_t start;
    uint16_t end;
};

struct Cartridge {
    CartridgeMetadata metadata;
    CartridgeConfig config;
    bool loaded = false;
    std::vector<DeviceConfig> busDevices;
    std::vector<uint8_t> romData;
    std::vector<uint8_t> vramData;
    std::vector<uint8_t> dbgData;
    std::string romFileName;
    std::string vramFileName;
    std::string dbgFileName;
    std::string dbgFilePath;
    std::string sdCardPath;
    std::string sourceZipPath;
    std::string version;
};

} // namespace Core
