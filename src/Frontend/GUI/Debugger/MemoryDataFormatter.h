#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "Hardware/Core/Bus.h"

namespace GUI {

template <typename Fn>
inline void ForEachActiveBusDevice(std::span<const Hardware::DeviceRegistration> devices, Fn&& fn) {
    for (const auto& reg : devices) {
        if (reg.enabled && !reg.isVirtual && reg.device != nullptr) {
            fn(reg);
        }
    }
}

[[nodiscard]] inline const Hardware::DeviceRegistration* FindActiveBusDeviceAt(
    std::span<const Hardware::DeviceRegistration> devices, Hardware::Word addr) noexcept {
    for (const auto& reg : devices) {
        if (reg.enabled && !reg.isVirtual && reg.device != nullptr &&
            addr >= reg.startAddress && addr <= reg.endAddress) {
            return &reg;
        }
    }
    return nullptr;
}

enum class DataWidth : std::uint8_t { Byte8, Word16 };

struct DetectedAsciiString {
    uint16_t address{0};
    int length{0};
    std::string text;
};

class MemoryDataFormatter {
public:
    [[nodiscard]] static uint16_t ReadWordLE(const Hardware::Bus& bus, uint16_t addr) noexcept {
        const auto low = static_cast<uint16_t>(bus.ReadDirect(addr));
        const auto high = static_cast<uint16_t>(bus.ReadDirect(static_cast<Hardware::Word>(addr + 1)));
        return static_cast<uint16_t>(low | (high << 8U));
    }

    [[nodiscard]] static std::vector<DetectedAsciiString> DetectAsciiStrings(
        const Hardware::Bus& bus, uint16_t startAddr, uint16_t endAddr, size_t minLength = 3);
    [[nodiscard]] static std::string FormatAsCArray(
        const Hardware::Bus& bus, uint16_t startAddr, uint16_t endAddr, DataWidth width, size_t maxPreviewItems = 24);
};

}  // namespace GUI
