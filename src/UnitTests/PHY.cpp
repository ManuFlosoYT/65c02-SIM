#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using PHY_Test = TestHelpers::CpuTestFixture;

TEST_F(PHY_Test, PHY) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_PHY);
    bus.Write(0x4001, INS_STP);

    cpu.Y = 0x42;
    cpu.SP = 0x01FF;

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x01FF), 0x42);
    EXPECT_EQ(cpu.SP, 0x01FE);
}