#include "Frontend/GUI/Video/VRAMBitmapCodec.h"

#include <array>
#include <chrono>
#include <format>

namespace GUI {

namespace {

constexpr std::array<VRAMBitmapCodec::RGBTriple, 64> BuildVramPaletteLut() noexcept {
    std::array<VRAMBitmapCodec::RGBTriple, 64> lut{};
    for (size_t i = 0; i < 64; ++i) {
        lut[i] = VRAMBitmapCodec::Decode2BitColor(static_cast<uint8_t>(i));
    }
    return lut;
}

void WriteLE16(std::vector<uint8_t>& out, uint16_t val) {
    out.push_back(static_cast<uint8_t>(val & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 8U) & 0xFFU));
}

void WriteLE32(std::vector<uint8_t>& out, uint32_t val) {
    out.push_back(static_cast<uint8_t>(val & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((val >> 24U) & 0xFFU));
}

}  // namespace

void VRAMBitmapCodec::ConvertVRAMToRGB(const Hardware::GPU& gpu, std::span<uint8_t> dstRgb) {
    static constexpr auto kPaletteLut = BuildVramPaletteLut();
    static constexpr size_t kPixelCount =
        static_cast<size_t>(Hardware::GPU::VRAM_WIDTH) * Hardware::GPU::VRAM_HEIGHT;
    static_assert(sizeof(Hardware::GPU::VRAMBuffer) == kPixelCount);

    if (dstRgb.size() < kPixelCount * 3U) {
        return;
    }

    const auto& frame = gpu.AcquireLatestFrame();
    const Hardware::Byte* src = frame[0].data();
    for (size_t i = 0; i < kPixelCount; ++i) {
        const RGBTriple c = kPaletteLut[src[i] & 0x3FU];
        dstRgb[i * 3U + 0U] = c.r;
        dstRgb[i * 3U + 1U] = c.g;
        dstRgb[i * 3U + 2U] = c.b;
    }
}

std::vector<uint8_t> VRAMBitmapCodec::EncodeRGB24ToBMP(int width, int height, std::span<const uint8_t> rgb) {
    if (width <= 0 || height <= 0) {
        return {};
    }
    const size_t requiredBytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 3U;
    if (rgb.size() < requiredBytes) {
        return {};
    }

    const uint32_t rowBytes = static_cast<uint32_t>(width) * 3U;
    const uint32_t stride = (rowBytes + 3U) & ~3U;
    const uint32_t padBytes = stride - rowBytes;
    const uint32_t imageSize = stride * static_cast<uint32_t>(height);
    const uint32_t fileSize = 54U + imageSize;

    std::vector<uint8_t> bmp;
    bmp.reserve(fileSize);

    // BITMAPFILEHEADER
    bmp.push_back('B');
    bmp.push_back('M');
    WriteLE32(bmp, fileSize);
    WriteLE16(bmp, 0);
    WriteLE16(bmp, 0);
    WriteLE32(bmp, 54U);

    // BITMAPINFOHEADER
    WriteLE32(bmp, 40U);
    WriteLE32(bmp, static_cast<uint32_t>(width));
    WriteLE32(bmp, static_cast<uint32_t>(height));
    WriteLE16(bmp, 1U);
    WriteLE16(bmp, 24U);
    WriteLE32(bmp, 0U);
    WriteLE32(bmp, imageSize);
    WriteLE32(bmp, 0U);
    WriteLE32(bmp, 0U);
    WriteLE32(bmp, 0U);
    WriteLE32(bmp, 0U);

    for (int y = height - 1; y >= 0; --y) {
        const size_t rowOffset = static_cast<size_t>(y) * static_cast<size_t>(width) * 3U;
        for (int x = 0; x < width; ++x) {
            const size_t px = rowOffset + static_cast<size_t>(x) * 3U;
            bmp.push_back(rgb[px + 2U]);
            bmp.push_back(rgb[px + 1U]);
            bmp.push_back(rgb[px + 0U]);
        }
        for (uint32_t p = 0; p < padBytes; ++p) {
            bmp.push_back(0U);
        }
    }

    return bmp;
}

std::string VRAMBitmapCodec::MakeCaptureFilenamePrefix() {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto days = std::chrono::floor<std::chrono::days>(now);
    const std::chrono::year_month_day ymd{days};
    const std::chrono::hh_mm_ss hms{now - days};
    return std::format("65C02-SIM_VRAM_CAPTURE_{:04d}-{:02d}-{:02d}-{:02d}-{:02d}-{:02d}.",
                       static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()),
                       static_cast<unsigned>(ymd.day()), hms.hours().count(),
                       hms.minutes().count(), hms.seconds().count());
}

}  // namespace GUI
