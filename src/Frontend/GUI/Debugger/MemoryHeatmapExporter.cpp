#include "Frontend/GUI/Debugger/MemoryHeatmapExporter.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"

namespace GUI {

namespace {

std::string FormatTimestampFilename(const char* pattern) {
    const time_t rawTime = time(nullptr);
    struct tm* tmInfo = localtime(&rawTime);
    if (tmInfo == nullptr) {
        return {};
    }
    std::array<char, 64> buffer{};
    if (strftime(buffer.data(), buffer.size(), pattern, tmInfo) == 0) {
        return {};
    }
    return std::string(buffer.data());
}

bool SavePixelsAsBmpFile(std::span<const uint32_t> pixels, const std::string& path) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        DebugTexture2D::kSize,
        DebugTexture2D::kSize,
        SDL_PIXELFORMAT_RGBA32,
        const_cast<uint32_t*>(pixels.data()),
        DebugTexture2D::kSize * static_cast<int>(sizeof(uint32_t)));
    if (surface == nullptr) {
        return false;
    }
    const bool ok = SDL_SaveBMP(surface, path.c_str());
    SDL_DestroySurface(surface);
    return ok;
}

std::vector<uint8_t> EncodePixelsAsBmpBytes(std::span<const uint32_t> pixels) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        DebugTexture2D::kSize,
        DebugTexture2D::kSize,
        SDL_PIXELFORMAT_RGBA32,
        const_cast<uint32_t*>(pixels.data()),
        DebugTexture2D::kSize * static_cast<int>(sizeof(uint32_t)));
    if (surface == nullptr) {
        return {};
    }

    SDL_IOStream* io = SDL_IOFromDynamicMem();
    std::vector<uint8_t> bytes;
    if (io != nullptr) {
        if (SDL_SaveBMP_IO(surface, io, false)) {
            const Sint64 size = SDL_GetIOSize(io);
            if (size > 0 && SDL_SeekIO(io, 0, SDL_IO_SEEK_SET) >= 0) {
                bytes.resize(static_cast<size_t>(size));
                const size_t readBytes = SDL_ReadIO(io, bytes.data(), bytes.size());
                bytes.resize(readBytes);
            }
        }
        SDL_CloseIO(io);
    }
    SDL_DestroySurface(surface);
    return bytes;
}

}  // namespace

void MemoryHeatmapExporter::BuildHeatmapPixels(std::span<const uint32_t> readCounts,
                                                 std::span<const uint32_t> writeCounts,
                                                 std::span<uint32_t, DebugTexture2D::kPixelCount> outPixels) {
    const size_t count = std::min({readCounts.size(), writeCounts.size(), outPixels.size()});
    uint32_t maxAccess = 0;
    for (size_t i = 0; i < count; ++i) {
        maxAccess = std::max({maxAccess, readCounts[i], writeCounts[i]});
    }

    if (maxAccess == 0) {
        std::fill(outPixels.begin(), outPixels.end(), 0xFF000000U);
        return;
    }

    const float invLogMax255 = 255.0F / std::log(static_cast<float>(maxAccess) + 1.0F);
    for (size_t i = 0; i < count; ++i) {
        const uint32_t w = writeCounts[i];
        const uint32_t r = readCounts[i];
        const uint8_t red = (w > 0) ? static_cast<uint8_t>(std::log(static_cast<float>(w) + 1.0F) * invLogMax255) : 0;
        const uint8_t blue = (r > 0) ? static_cast<uint8_t>(std::log(static_cast<float>(r) + 1.0F) * invLogMax255) : 0;
        outPixels[i] = static_cast<uint32_t>(red) | (static_cast<uint32_t>(blue) << 16U) | 0xFF000000U;
    }
}

std::string MemoryHeatmapExporter::GenerateRawData(std::span<const uint32_t> readCounts,
                                                   std::span<const uint32_t> writeCounts) {
    std::ostringstream oss;
    oss << "DIR: R/W\n";
    const size_t count = std::min(readCounts.size(), writeCounts.size());
    for (size_t i = 0; i < count; ++i) {
        const uint32_t r = readCounts[i];
        const uint32_t w = writeCounts[i];
        if (r > 0 || w > 0) {
            oss << "0x" << std::uppercase << std::setfill('0') << std::setw(4) << std::hex << i
                << ": " << std::dec << r << '/' << w << '\n';
        }
    }
    return oss.str();
}

void MemoryHeatmapExporter::ExportRaw(std::span<const uint32_t> readCounts,
                                      std::span<const uint32_t> writeCounts) {
    std::string raw = GenerateRawData(readCounts, writeCounts);
    if (!Frontend::Platform::SupportsLocalFilesystem()) {
        Frontend::Platform::DownloadBytes(
            "profiler_raw.txt",
            std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(raw.data()), raw.size()));
        return;
    }

    Frontend::Platform::SaveFile(
        {
            .key = "SaveProfilerRawKey",
            .title = "Save Profiler Raw Data",
            .nativeFilters = ".txt",
            .defaultFileName = FormatTimestampFilename("65C02-SIM_PROFILER_RAW_%Y-%m-%d-%H-%M-%S."),
        },
        [raw = std::move(raw)](const std::string& filePath) {
            std::ofstream outFile(filePath);
            if (outFile.is_open()) {
                outFile << raw;
            }
        });
}

void MemoryHeatmapExporter::ExportBmp(std::span<const uint32_t, DebugTexture2D::kPixelCount> pixels) {
    if (!Frontend::Platform::SupportsLocalFilesystem()) {
        const std::vector<uint8_t> bmpBytes = EncodePixelsAsBmpBytes(pixels);
        if (!bmpBytes.empty()) {
            Frontend::Platform::DownloadBytes("profiler_heatmap.bmp", bmpBytes);
        }
        return;
    }

    std::vector<uint32_t> pixelCopy(pixels.begin(), pixels.end());
    Frontend::Platform::SaveFile(
        {
            .key = "SaveProfilerImageKey",
            .title = "Save Profiler Heatmap",
            .nativeFilters = ".bmp",
            .defaultFileName = FormatTimestampFilename("65C02-SIM_PROFILER_EXPORT_%Y-%m-%d-%H-%M-%S."),
        },
        [pixelCopy = std::move(pixelCopy)](const std::string& imgPath) {
            SavePixelsAsBmpFile(pixelCopy, imgPath);
        });
}

}  // namespace GUI
