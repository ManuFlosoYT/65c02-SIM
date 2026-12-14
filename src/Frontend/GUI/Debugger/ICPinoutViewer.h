#pragma once

#include <cstdint>

#include "Hardware/Core/LogicAnalyzer.h"

namespace GUI {

struct BusDeviceRanges {
    uint16_t viaStart = 0x6000;
    uint16_t viaEnd = 0x600F;
    uint16_t aciaStart = 0x5000;
    uint16_t aciaEnd = 0x5003;
};

class ICPinoutViewer {
public:
    static void Draw(int& selectedChip,
                     const Hardware::LogicSample& sample,
                     const BusDeviceRanges& busRanges,
                     float availWidth,
                     float availHeight);
};

}  // namespace GUI
