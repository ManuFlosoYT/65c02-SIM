#include "Hardware/Audio/NSF/NSFImageParser.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Hardware::NSF {

namespace {

std::string ReadFixedCString(std::span<const uint8_t> bytes) {
    std::string out;
    out.reserve(bytes.size());
    for (uint8_t b : bytes) {
        if (b == 0U) {
            break;
        }
        out.push_back(static_cast<char>(b));
    }
    return out;
}

uint16_t ReadLE16(std::span<const uint8_t> data, size_t offset) {
    return static_cast<uint16_t>(data[offset]) | (static_cast<uint16_t>(data[offset + 1U]) << 8U);
}

uint32_t ReadLE32(std::span<const uint8_t> data, size_t offset) {
    return static_cast<uint32_t>(data[offset]) | (static_cast<uint32_t>(data[offset + 1U]) << 8U) |
           (static_cast<uint32_t>(data[offset + 2U]) << 16U) | (static_cast<uint32_t>(data[offset + 3U]) << 24U);
}

void ParseNSFeChunks(std::span<const uint8_t> chunkStream, int targetSongZeroBased, ParsedNSFImage& out,
                     bool allowDataAndInfo) {
    size_t pos = 0;
    while (pos + 8U <= chunkStream.size()) {
        const uint32_t chunkSize = ReadLE32(chunkStream, pos);
        const std::array<char, 4> fourCCBytes = {
            static_cast<char>(chunkStream[pos + 4U]),
            static_cast<char>(chunkStream[pos + 5U]),
            static_cast<char>(chunkStream[pos + 6U]),
            static_cast<char>(chunkStream[pos + 7U]),
        };
        const std::string_view fourCC(fourCCBytes.data(), fourCCBytes.size());
        pos += 8U;
        if (chunkSize > chunkStream.size() - pos) {
            break;
        }
        const std::span<const uint8_t> chunk = chunkStream.subspan(pos, chunkSize);
        pos += chunkSize;

        if (fourCC == "NEND") {
            break;
        }
        if (allowDataAndInfo && fourCC == "INFO" && chunk.size() >= 9U) {
            out.loadAddr = ReadLE16(chunk, 0U);
            out.initAddr = ReadLE16(chunk, 2U);
            out.playAddr = ReadLE16(chunk, 4U);
            out.palNtscBits = chunk[6U];
            out.totalSongs = std::max<uint8_t>(1U, chunk[8U]);
            out.startingSong = (chunk.size() >= 10U) ? static_cast<uint8_t>(chunk[9U] + 1U) : 1U;
        } else if (allowDataAndInfo && fourCC == "DATA") {
            out.payload = chunk;
        } else if (allowDataAndInfo && fourCC == "BANK") {
            out.hasExplicitBanks = true;
            for (size_t i = 0; i < std::min<size_t>(8U, chunk.size()); ++i) {
                out.bankswitchInit[i] = chunk[i];
            }
        } else if (fourCC == "time") {
            const size_t idx = static_cast<size_t>(std::max(0, targetSongZeroBased));
            if ((idx + 1U) * 4U <= chunk.size()) {
                const auto ms = static_cast<int32_t>(ReadLE32(chunk, idx * 4U));
                if (ms > 0) {
                    out.metaDurationSec = static_cast<double>(ms) / 1000.0;
                }
            }
        } else if (fourCC == "auth") {
            size_t strPos = 0;
            auto nextStr = [&]() -> std::string {
                std::string s;
                while (strPos < chunk.size() && chunk[strPos] != 0U) {
                    s.push_back(static_cast<char>(chunk[strPos++]));
                }
                if (strPos < chunk.size() && chunk[strPos] == 0U) {
                    ++strPos;
                }
                return s;
            };
            if (strPos < chunk.size()) {
                out.songName = nextStr();
            }
            if (strPos < chunk.size()) {
                out.artist = nextStr();
            }
            if (strPos < chunk.size()) {
                out.copyright = nextStr();
            }
        }
    }
}

}  // namespace

ParsedNSFImage NSFImageParser::Parse(std::span<const uint8_t> nsfData, int requestedSongIndex) {
    ParsedNSFImage img;
    if (nsfData.size() >= 4U && nsfData[0] == 'N' && nsfData[1] == 'S' && nsfData[2] == 'F' && nsfData[3] == 'E') {
        const int songZero = (requestedSongIndex > 0) ? (requestedSongIndex - 1) : 0;
        ParseNSFeChunks(nsfData.subspan(4U), songZero, img, true);
        if (img.payload.empty()) {
            img.error = "NSFE image missing DATA chunk";
            return img;
        }
        if (img.loadAddr < 0x6000U) {
            img.error = "NSF load address below $6000 is unsupported";
            return img;
        }
        img.valid = true;
        return img;
    }

    if (nsfData.size() < 128U || nsfData[0] != 'N' || nsfData[1] != 'E' || nsfData[2] != 'S' || nsfData[3] != 'M' ||
        nsfData[4] != 0x1AU) {
        img.error = "Invalid NSF header magic or file too small (< 128 bytes)";
        return img;
    }

    img.version = nsfData[5];
    img.totalSongs = std::max<uint8_t>(1U, nsfData[6]);
    img.startingSong = std::clamp<uint8_t>(nsfData[7], 1U, img.totalSongs);
    img.loadAddr = ReadLE16(nsfData, 8U);
    img.initAddr = ReadLE16(nsfData, 10U);
    img.playAddr = ReadLE16(nsfData, 12U);
    img.songName = ReadFixedCString(nsfData.subspan(0x0EU, 32U));
    img.artist = ReadFixedCString(nsfData.subspan(0x2EU, 32U));
    img.copyright = ReadFixedCString(nsfData.subspan(0x4EU, 32U));
    img.playSpeedNtsc = ReadLE16(nsfData, 0x6EU);
    for (size_t i = 0; i < 8U; ++i) {
        img.bankswitchInit[i] = nsfData[0x70U + i];
    }
    img.hasExplicitBanks =
        std::any_of(img.bankswitchInit.begin(), img.bankswitchInit.end(), [](uint8_t b) { return b != 0U; });
    img.playSpeedPal = ReadLE16(nsfData, 0x78U);
    img.palNtscBits = nsfData[0x7AU];

    if (img.loadAddr < 0x6000U) {
        img.error = "NSF load address below $6000 is unsupported";
        return img;
    }

    img.payload = nsfData.subspan(128U);
    if (img.version == 2U) {
        const uint32_t prgSize = static_cast<uint32_t>(nsfData[0x7DU]) |
                                 (static_cast<uint32_t>(nsfData[0x7EU]) << 8U) |
                                 (static_cast<uint32_t>(nsfData[0x7FU]) << 16U);
        if (prgSize > 0U && prgSize <= nsfData.size() - 128U) {
            img.payload = nsfData.subspan(128U, prgSize);
            const int songZero = (requestedSongIndex > 0) ? (requestedSongIndex - 1)
                                                          : (static_cast<int>(img.startingSong) - 1);
            ParseNSFeChunks(nsfData.subspan(128U + prgSize), songZero, img, false);
        }
    }

    if (img.payload.empty()) {
        img.error = "NSF payload is empty";
        return img;
    }

    img.valid = true;
    return img;
}

}  // namespace Hardware::NSF
