#pragma once

#include <gtest/gtest.h>

#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Memory/RAM.h"

namespace TestHelpers {

class CpuTestFixture : public ::testing::Test {
protected:
    void SetUp() override {
        bus.RegisterDevice(0x0000U, 0xFFFFU, &ram);
        cpu.Reset();
    }

    Hardware::Bus bus;
    Hardware::RAM ram{Hardware::kBusSize};
    Hardware::CPU cpu;
};

}  // namespace TestHelpers
