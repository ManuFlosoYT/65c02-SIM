#pragma once

#include <cstdint>
#include <span>
#include <string>

#include "Hardware/Video/GPU.h"

namespace Control {
struct AppState;
}  // namespace Control

namespace GUI {

class VRAMImageIO {
public:
    static void ConvertVRAMToRGB(const Hardware::GPU& gpu, uint8_t* dst);
    static void LoadVRAMFromFile(const std::string& imgPath, Control::AppState& state);
    static void LoadVRAMFromBytes(std::span<const uint8_t> bytes, Control::AppState& state);
    static void ExportVRAMBMP(Control::AppState& state);
};

}  // namespace GUI
