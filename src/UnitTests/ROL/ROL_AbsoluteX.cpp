#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using ROL_AbsoluteX_Test = TestHelpers::CpuTestFixture;

TEST_F(ROL_AbsoluteX_Test, ROL_AbsoluteX) {
    cpu.C = 0;
    cpu.X = 0x04;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_ROL_ABSX);
    bus.Write(0x4001, 0x80);
    bus.Write(0x4002, 0x20);
    bus.Write(0x2084, 0x80);
    bus.Write(0x4003, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x2084), 0x00);
    EXPECT_TRUE(cpu.C);
    EXPECT_TRUE(cpu.Z);
}