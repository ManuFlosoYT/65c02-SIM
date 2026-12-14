#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "Hardware/Video/GPU.h"

namespace GUI {

class VRAMBitmapCodec {
public:
    struct RGBTriple {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
    };

    [[nodiscard]] static constexpr RGBTriple Decode2BitColor(uint8_t vramByte) noexcept {
        return RGBTriple{
            static_cast<uint8_t>(((vramByte >> 4U) & 0x03U) * 85U),
            static_cast<uint8_t>(((vramByte >> 2U) & 0x03U) * 85U),
            static_cast<uint8_t>((vramByte & 0x03U) * 85U),
        };
    }

    static void ConvertVRAMToRGB(const Hardware::GPU& gpu, std::span<uint8_t> dstRgb);
    [[nodiscard]] static std::vector<uint8_t> EncodeRGB24ToBMP(int width, int height, std::span<const uint8_t> rgb);
    [[nodiscard]] static std::string MakeCaptureFilenamePrefix();
};

}  // namespace GUI
