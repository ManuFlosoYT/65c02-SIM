#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace Hardware::NSF {

inline constexpr uint16_t kDefaultPlaySpeedNtscUs = 16639U;
inline constexpr uint16_t kDefaultPlaySpeedPalUs = 19997U;

struct ParsedNSFImage {
    double metaDurationSec = 0.0;
    std::span<const uint8_t> payload;
    std::string error;
    std::string songName;
    std::string artist;
    std::string copyright;
    std::array<uint8_t, 8> bankswitchInit{};
    uint16_t loadAddr = 0x8000;
    uint16_t initAddr = 0x8000;
    uint16_t playAddr = 0x8003;
    uint16_t playSpeedNtsc = kDefaultPlaySpeedNtscUs;
    uint16_t playSpeedPal = kDefaultPlaySpeedPalUs;
    uint8_t version = 1;
    uint8_t totalSongs = 1;
    uint8_t startingSong = 1;
    uint8_t palNtscBits = 0;
    bool valid = false;
    bool hasExplicitBanks = false;
};

class NSFImageParser {
public:
    [[nodiscard]] static ParsedNSFImage Parse(std::span<const uint8_t> nsfData, int requestedSongIndex);
};

}  // namespace Hardware::NSF
