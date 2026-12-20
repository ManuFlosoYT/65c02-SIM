#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Hardware::SDCardCrc {

consteval std::array<uint8_t, 256> MakeCrc7Table() noexcept {
    std::array<uint8_t, 256> table{};
    for (size_t i = 0; i < 256; ++i) {
        uint8_t crc = static_cast<uint8_t>(i);
        for (int j = 0; j < 8; ++j) {
            if ((crc & 0x80U) != 0) {
                crc ^= 0x89U;
            }
            crc = static_cast<uint8_t>(crc << 1);
        }
        table[i] = crc;
    }
    return table;
}

consteval std::array<uint16_t, 256> MakeCrc16Table() noexcept {
    std::array<uint16_t, 256> table{};
    for (size_t i = 0; i < 256; ++i) {
        uint16_t crc = static_cast<uint16_t>(i << 8);
        for (int j = 0; j < 8; ++j) {
            if ((crc & 0x8000U) != 0) {
                crc = static_cast<uint16_t>((crc << 1) ^ 0x1021U);
            } else {
                crc = static_cast<uint16_t>(crc << 1);
            }
        }
        table[i] = crc;
    }
    return table;
}

inline constexpr std::array<uint8_t, 256> kCrc7Table = MakeCrc7Table();
inline constexpr std::array<uint16_t, 256> kCrc16Table = MakeCrc16Table();

[[nodiscard]] constexpr uint8_t ComputeCrc7(std::span<const uint8_t, 6> buffer) noexcept {
    uint8_t crc = 0;
    for (size_t i = 0; i < 5; ++i) {
        crc = kCrc7Table[static_cast<uint8_t>(crc ^ buffer[i])];
    }
    return static_cast<uint8_t>(crc | 1U);
}

[[nodiscard]] constexpr uint16_t ComputeCrc16(std::span<const uint8_t, 512> buffer) noexcept {
    uint16_t crc = 0;
    for (uint8_t byte : buffer) {
        const uint8_t idx = static_cast<uint8_t>((crc >> 8) ^ byte);
        crc = static_cast<uint16_t>((crc << 8) ^ kCrc16Table[idx]);
    }
    return crc;
}

}  // namespace Hardware::SDCardCrc
