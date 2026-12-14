#include "Frontend/GUI/Debugger/MemoryHeatmapExporter.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Hardware/Core/Logger.h"

namespace GUI {

namespace {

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

    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    Frontend::Platform::SaveFile(
        {
            .key = "SaveProfilerRawKey",
            .title = "Save Profiler Raw Data",
            .nativeFilters = ".txt",
            .defaultFileName = std::format("65C02-SIM_PROFILER_RAW_{:%Y-%m-%d-%H-%M-%S}", now),
        },
        [raw = std::move(raw)](const std::string& filePath) {
            std::ofstream outFile(filePath, std::ios::binary | std::ios::trunc);
            if (!outFile.is_open()) {
                Core::Logger::Error("Failed to open profiler raw export path: {}", filePath);
                return;
            }
            outFile.write(raw.data(), static_cast<std::streamsize>(raw.size()));
            outFile.flush();
            if (!outFile) {
                Core::Logger::Error("Failed while writing profiler raw export: {}", filePath);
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
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    Frontend::Platform::SaveFile(
        {
            .key = "SaveProfilerImageKey",
            .title = "Save Profiler Heatmap",
            .nativeFilters = ".bmp",
            .defaultFileName = std::format("65C02-SIM_PROFILER_EXPORT_{:%Y-%m-%d-%H-%M-%S}", now),
        },
        [pixelCopy = std::move(pixelCopy)](const std::string& imgPath) {
            if (!SavePixelsAsBmpFile(pixelCopy, imgPath)) {
                Core::Logger::Error("Failed to save profiler BMP heatmap: {}", imgPath);
            }
        });
}

}  // namespace GUI
