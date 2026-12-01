#include "Frontend/GUI/Video/VRAMImageIO.h"

#include "Frontend/GL/GLLoader.h"
#include <SDL3/SDL.h>

#include <array>
#include <bit>
#include <ctime>
#include <fstream>
#include <vector>

#include "Frontend/GUI/CustomFileDialog.h"

#ifdef TARGET_WASM
#include "Frontend/web/WebFileUtils.h"
#endif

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

void VRAMImageIO::LoadVRAMFromFile(const std::string& imgPath, Control::AppState& state) {
    std::ifstream file(imgPath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return;
    }

    std::streamsize fileSize = file.tellg();
    if (fileSize > 0) {
        file.seekg(0, std::ios::beg);
        std::vector<unsigned char> buf(static_cast<size_t>(fileSize));
        if (file.read(std::bit_cast<char*>(buf.data()), fileSize)) {
            if (state.backend) {
                Hardware::GPU& gpu = state.backend->GetGPU();
                gpu.LoadVRAM(buf);
            }
        }
    }
}

void VRAMImageIO::ExportVRAMBMP(Control::AppState& state) {
#ifdef TARGET_WASM
    std::string tempPath = "/tmp/vram_capture.bmp";
    std::vector<unsigned char> pixels;
    int capW = Hardware::GPU::VRAM_WIDTH;
    int capH = Hardware::GPU::VRAM_HEIGHT;
    pixels.resize(static_cast<std::size_t>(capW) * static_cast<std::size_t>(capH) * 3);
    if (!state.backend) {
        return;
    }
    Hardware::GPU& gpu = state.backend->GetGPU();
    ConvertVRAMToRGB(gpu, pixels.data());
    SDL_Surface* surface = SDL_CreateSurfaceFrom(capW, capH, SDL_PIXELFORMAT_RGB24, pixels.data(), capW * 3);
    if (surface != nullptr) {
        SDL_SaveBMP(surface, tempPath.c_str());
        SDL_DestroySurface(surface);
        std::ifstream ifs(tempPath, std::ios::binary);
        std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        WebFileUtils::download_file("vram_capture.bmp", buffer.data(), buffer.size());
    }
#else
    if (!Frontend::CustomFileDialog::IsOpened()) {
        time_t currentTime = time(nullptr);
        struct tm* tmInfo = localtime(&currentTime);
        std::array<char, 64> filenameBuffer{};
        if (tmInfo != nullptr) {
            static_cast<void>(strftime(filenameBuffer.data(), filenameBuffer.size(),
                                       "65C02-SIM_VRAM_CAPTURE_%Y-%m-%d-%H-%M-%S.", tmInfo));
        }

        Frontend::CustomFileDialog::OpenDialog("SaveVRAMImageKey", "Save VRAM Image", ".bmp", ".",
                                                filenameBuffer.data());
    }
#endif
}

#ifndef TARGET_WASM
void VRAMImageIO::HandleVRAMLoadDialog(Control::AppState& state) {
    if (!Frontend::CustomFileDialog::Display("ChooseVRAMImageKey")) {
        return;
    }

    if (Frontend::CustomFileDialog::IsOk()) {
        std::string imgPath = Frontend::CustomFileDialog::GetFilePathName();
        LoadVRAMFromFile(imgPath, state);
    }
    Frontend::CustomFileDialog::Close();
}

void VRAMImageIO::HandleVRAMSaveDialog(Control::AppState& state) {
    if (!Frontend::CustomFileDialog::Display("SaveVRAMImageKey")) {
        return;
    }

    if (Frontend::CustomFileDialog::IsOk()) {
        std::string imgPath = Frontend::CustomFileDialog::GetFilePathName();

        std::vector<unsigned char> pixels;
        int capW = 0;
        int capH = 0;

        if (state.render.lastDisplayTex != 0 && state.render.lastDisplayTex != state.render.vramTexture && state.render.lastDisplayW > 0) {
            capW = state.render.lastDisplayW;
            capH = state.render.lastDisplayH;
            pixels.resize(static_cast<std::size_t>(capW) * static_cast<std::size_t>(capH) * 3);
            glBindTexture(GL_TEXTURE_2D, state.render.lastDisplayTex);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            glBindTexture(GL_TEXTURE_2D, 0);
        } else {
            capW = Hardware::GPU::VRAM_WIDTH;
            capH = Hardware::GPU::VRAM_HEIGHT;
            pixels.resize(static_cast<std::size_t>(capW) * static_cast<std::size_t>(capH) * 3);
            if (state.backend) {
                Hardware::GPU& gpu = state.backend->GetGPU();
                ConvertVRAMToRGB(gpu, pixels.data());
            }
        }

        SDL_Surface* surface = SDL_CreateSurfaceFrom(capW, capH, SDL_PIXELFORMAT_RGB24, pixels.data(), capW * 3);
        if (surface != nullptr) {
            SDL_SaveBMP(surface, imgPath.c_str());
            SDL_DestroySurface(surface);
        }
    }
    Frontend::CustomFileDialog::Close();
}
#endif

}  // namespace GUI
