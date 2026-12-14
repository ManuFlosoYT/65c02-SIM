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

enum class PinLogicState : std::int8_t {
    Inactive = -1,
    Low = 0,
    High = 1
};

class ICPinoutViewer {
public:
    void Draw(const Hardware::LogicSample& sample,
              const BusDeviceRanges& busRanges,
              float availWidth);

    void Reset() noexcept { selectedChip_ = 0; }

private:
    int selectedChip_ = 0;
};

}  // namespace GUI
