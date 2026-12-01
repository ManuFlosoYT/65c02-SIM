#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace Frontend::EmbeddedFFmpeg {

struct LibEntry {
    std::string_view soname;
    const uint8_t* compressedData;
    std::size_t compressedSize;
    std::size_t rawSize;
};

std::span<const LibEntry> GetLibraries() noexcept;

}  // namespace Frontend::EmbeddedFFmpeg
