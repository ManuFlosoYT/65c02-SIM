#include "Frontend/GUI/Video/VRAMImageIO.h"

#include <array>
#include <bit>
#include <chrono>
#include <format>
#include <fstream>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/GL/GLLoader.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"

namespace GUI {

namespace {

struct RGBTriple {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

constexpr std::array<RGBTriple, 64> BuildVramPaletteLut() noexcept {
    std::array<RGBTriple, 64> lut{};
    for (size_t i = 0; i < 64; ++i) {
        lut[i] = RGBTriple{
            static_cast<uint8_t>(((i >> 4U) & 0x03U) * 85U),
            static_cast<uint8_t>(((i >> 2U) & 0x03U) * 85U),
            static_cast<uint8_t>((i & 0x03U) * 85U),
        };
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

std::vector<uint8_t> EncodeRGB24ToBMP(int width, int height, std::span<const uint8_t> rgb) {
    if (width <= 0 || height <= 0) {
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

std::string MakeCaptureFilenamePrefix() {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto days = std::chrono::floor<std::chrono::days>(now);
    const std::chrono::year_month_day ymd{days};
    const std::chrono::hh_mm_ss hms{now - days};
    return std::format("65C02-SIM_VRAM_CAPTURE_{:04d}-{:02d}-{:02d}-{:02d}-{:02d}-{:02d}.",
                       static_cast<int>(ymd.year()), static_cast<unsigned>(ymd.month()),
                       static_cast<unsigned>(ymd.day()), hms.hours().count(),
                       hms.minutes().count(), hms.seconds().count());
}

}  // namespace

void VRAMImageIO::ConvertVRAMToRGB(const Hardware::GPU& gpu, uint8_t* dst) {
    static constexpr auto kPaletteLut = BuildVramPaletteLut();
    static constexpr size_t kPixelCount =
        static_cast<size_t>(Hardware::GPU::VRAM_WIDTH) * Hardware::GPU::VRAM_HEIGHT;
    static_assert(sizeof(Hardware::GPU::VRAMBuffer) == kPixelCount);

    const auto& frame = gpu.AcquireLatestFrame();
    const Hardware::Byte* src = frame[0].data();
    for (size_t i = 0; i < kPixelCount; ++i) {
        const RGBTriple c = kPaletteLut[src[i] & 0x3FU];
        dst[i * 3U + 0U] = c.r;
        dst[i * 3U + 1U] = c.g;
        dst[i * 3U + 2U] = c.b;
    }
}

void VRAMImageIO::LoadVRAMFromBytes(std::span<const uint8_t> bytes, Control::AppState& state) {
    if (bytes.empty() || !state.backend) {
        return;
    }
    state.backend->GetGPU().LoadVRAM(bytes);
    state.render.vramNeedsRefresh = true;
}

void VRAMImageIO::LoadVRAMFromFile(const std::string& imgPath, Control::AppState& state) {
    std::ifstream file(imgPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return;
    }

    const std::streamsize fileSize = file.tellg();
    if (fileSize > 0) {
        file.seekg(0, std::ios::beg);
        std::vector<uint8_t> buf(static_cast<size_t>(fileSize));
        if (file.read(std::bit_cast<char*>(buf.data()), fileSize)) {
            LoadVRAMFromBytes(buf, state);
        }
    }
}

void VRAMImageIO::ExportVRAMBMP(Control::AppState& state) {
    if (!Frontend::Platform::SupportsLocalFilesystem()) {
        if (!state.backend) {
            return;
        }
        constexpr int capW = Hardware::GPU::VRAM_WIDTH;
        constexpr int capH = Hardware::GPU::VRAM_HEIGHT;
        std::vector<uint8_t> pixels(static_cast<size_t>(capW) * static_cast<size_t>(capH) * 3U);
        ConvertVRAMToRGB(state.backend->GetGPU(), pixels.data());
        const std::vector<uint8_t> bmp = EncodeRGB24ToBMP(capW, capH, pixels);
        Frontend::Platform::DownloadBytes("vram_capture.bmp", bmp);
        return;
    }

    Frontend::Platform::FileDialogRequest req{
        .key = "SaveVRAMImageKey",
        .title = "Save VRAM Image",
        .nativeFilters = ".bmp",
        .webAccept = ".bmp",
        .defaultPath = ".",
        .defaultFileName = MakeCaptureFilenamePrefix(),
    };

    Frontend::Platform::SaveFile(req, [&state](const std::string& imgPath) {
        std::vector<uint8_t> pixels;
        int capW = 0;
        int capH = 0;

        if (state.render.lastDisplayTex != 0 && state.render.lastDisplayTex != state.render.vramTexture &&
            state.render.lastDisplayW > 0 && state.render.lastDisplayH > 0) {
            capW = state.render.lastDisplayW;
            capH = state.render.lastDisplayH;
            pixels.resize(static_cast<size_t>(capW) * static_cast<size_t>(capH) * 3U);
            glBindTexture(GL_TEXTURE_2D, state.render.lastDisplayTex);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            glBindTexture(GL_TEXTURE_2D, 0);
        } else {
            capW = Hardware::GPU::VRAM_WIDTH;
            capH = Hardware::GPU::VRAM_HEIGHT;
            pixels.resize(static_cast<size_t>(capW) * static_cast<size_t>(capH) * 3U);
            if (state.backend) {
                ConvertVRAMToRGB(state.backend->GetGPU(), pixels.data());
            }
        }

        const std::vector<uint8_t> bmp = EncodeRGB24ToBMP(capW, capH, pixels);
        std::ofstream ofs(imgPath, std::ios::binary | std::ios::trunc);
        if (ofs.is_open() && !bmp.empty()) {
            ofs.write(std::bit_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
        }
    });
}

}  // namespace GUI
