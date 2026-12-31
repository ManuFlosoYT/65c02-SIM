#pragma once

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "Hardware/Core/HardwareConstants.h"

namespace TestHelpers::FontTest {

inline constexpr size_t kVramWidth = Hardware::VideoConstants::kVramWidth;
inline constexpr size_t kVramHeight = Hardware::VideoConstants::kVramHeightDrawableByCpu;

inline std::array<std::array<uint8_t, kVramWidth>, kVramHeight> simulatedVram{};

inline void ClearSimulatedVram() noexcept {
    for (auto& row : simulatedVram) {
        row.fill(0U);
    }
}

inline void PutSimulatedPixel(int8_t x, int8_t y, uint8_t color) noexcept {
    if (x >= 0 && static_cast<size_t>(x) < kVramWidth &&
        y >= 0 && static_cast<size_t>(y) < kVramHeight) {
        simulatedVram[static_cast<size_t>(y)][static_cast<size_t>(x)] = color;
    }
}

template <size_t Height, size_t Width, typename GlyphTable>
void VerifyGlyphAt(const GlyphTable& glyphs, uint8_t rowMask, int8_t originX, int8_t originY, char ch, uint8_t color) {
    ASSERT_GE(ch, 32);
    ASSERT_LE(ch, 126);
    const auto* glyph = glyphs[static_cast<uint8_t>(ch) - 32U];
    for (size_t r = 0; r < Height; ++r) {
        const uint8_t rowBits = glyph[r];
        for (size_t c = 0; c < Width; ++c) {
            const bool expectedPixel = (rowBits & (rowMask >> c)) != 0U;
            const auto actualPixel =
                simulatedVram[static_cast<size_t>(originY) + r][static_cast<size_t>(originX) + c];
            EXPECT_EQ(actualPixel, expectedPixel ? color : 0U)
                << "Mismatch for char '" << ch << "' at offset (" << c << ", " << r << ")";
        }
    }
}

}  // namespace TestHelpers::FontTest
