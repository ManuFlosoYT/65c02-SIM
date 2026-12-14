#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace Control {

class SharePayloadCodec {
public:
    [[nodiscard]] static std::string Base64UrlEncode(std::span<const uint8_t> data);
    [[nodiscard]] static std::expected<std::vector<uint8_t>, std::string> EncodeZlibWithSizeHeader(
        std::span<const uint8_t> raw);
    [[nodiscard]] static std::vector<uint8_t> DecodeZlibWithSizeHeader(std::span<const uint8_t> encoded);
};

}  // namespace Control
