#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Hardware/Core/Bus.h"

namespace GUI {

enum class DataWidth : std::uint8_t { Byte8, Word16 };

struct DetectedAsciiString {
    uint16_t address{0};
    int length{0};
    std::string text;
};

class MemoryDataFormatter {
public:
    [[nodiscard]] static std::vector<DetectedAsciiString> DetectAsciiStrings(
        const Hardware::Bus& bus, uint16_t startAddr, uint16_t endAddr, size_t minLength = 3);
    [[nodiscard]] static std::string FormatAsCArray(
        const Hardware::Bus& bus, uint16_t startAddr, uint16_t endAddr, DataWidth width, size_t maxPreviewItems = 24);
};

}  // namespace GUI
