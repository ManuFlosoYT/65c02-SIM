#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using ROR_Absolute_Test = TestHelpers::CpuTestFixture;

TEST_F(ROR_Absolute_Test, ROR_Absolute) {
    cpu.C = 0;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_ROR_ABS);
    bus.Write(0x4001, 0x80);
    bus.Write(0x4002, 0x20);
    bus.Write(0x2080, 0x01);
    bus.Write(0x4003, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x2080), 0x00);
    EXPECT_TRUE(cpu.C);
    EXPECT_TRUE(cpu.Z);
    EXPECT_FALSE(cpu.N);
}