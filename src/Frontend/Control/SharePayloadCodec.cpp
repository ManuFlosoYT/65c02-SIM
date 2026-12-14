#include "Frontend/Control/SharePayloadCodec.h"

#include <miniz.h>

namespace Control {

std::string SharePayloadCodec::Base64UrlEncode(std::span<const uint8_t> data) {
    static constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string encoded;
    encoded.reserve(((data.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        uint32_t val = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < data.size()) {
            val |= static_cast<uint32_t>(data[i + 1]) << 8;
        }
        if (i + 2 < data.size()) {
            val |= static_cast<uint32_t>(data[i + 2]);
        }
        encoded.push_back(table[(val >> 18) & 0x3F]);
        encoded.push_back(table[(val >> 12) & 0x3F]);
        if (i + 1 < data.size()) {
            encoded.push_back(table[(val >> 6) & 0x3F]);
        }
        if (i + 2 < data.size()) {
            encoded.push_back(table[val & 0x3F]);
        }
    }
    return encoded;
}

std::expected<std::vector<uint8_t>, std::string> SharePayloadCodec::EncodeZlibWithSizeHeader(
    std::span<const uint8_t> raw) {
    const auto origSize = static_cast<uint32_t>(raw.size());
    const mz_ulong bound = mz_compressBound(origSize);
    std::vector<uint8_t> compressed(4 + bound);
    compressed[0] = static_cast<uint8_t>(origSize & 0xFF);
    compressed[1] = static_cast<uint8_t>((origSize >> 8) & 0xFF);
    compressed[2] = static_cast<uint8_t>((origSize >> 16) & 0xFF);
    compressed[3] = static_cast<uint8_t>((origSize >> 24) & 0xFF);

    mz_ulong compSize = bound;
    if (mz_compress(compressed.data() + 4, &compSize, raw.data(), origSize) != MZ_OK) {
        return std::unexpected("Failed to compress share payload.");
    }
    compressed.resize(4 + compSize);
    return compressed;
}

std::vector<uint8_t> SharePayloadCodec::DecodeZlibWithSizeHeader(std::span<const uint8_t> encoded) {
    if (encoded.size() <= 4) {
        return std::vector<uint8_t>(encoded.begin(), encoded.end());
    }
    const uint32_t origSize = static_cast<uint32_t>(encoded[0]) |
                              (static_cast<uint32_t>(encoded[1]) << 8) |
                              (static_cast<uint32_t>(encoded[2]) << 16) |
                              (static_cast<uint32_t>(encoded[3]) << 24);
    if (origSize > 0 && origSize <= 8U * 1024U * 1024U) {
        std::vector<uint8_t> uncompressed(origSize);
        mz_ulong destLen = origSize;
        if (mz_uncompress(uncompressed.data(), &destLen, encoded.data() + 4,
                          static_cast<mz_ulong>(encoded.size() - 4)) == MZ_OK &&
            destLen == origSize) {
            return uncompressed;
        }
    }
    return std::vector<uint8_t>(encoded.begin(), encoded.end());
}

}  // namespace Control
