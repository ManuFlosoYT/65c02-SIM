#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using STZ_Absolute_Test = TestHelpers::CpuTestFixture;

TEST_F(STZ_Absolute_Test, STZ_Absolute_ExecutesCorrectly) {
    cpu.PC = 0xFFFC;
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_STZ_ABS);
    bus.Write(0x4001, 0x00);
    bus.Write(0x4002, 0x20);
    bus.Write(0x4003, INS_STP);

    bus.Write(0x2000, 0xDD);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x2000), 0x00);
    EXPECT_EQ(cpu.PC, 0x4004);
}