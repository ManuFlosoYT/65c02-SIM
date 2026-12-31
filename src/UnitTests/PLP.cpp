#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using PLP_Test = TestHelpers::CpuTestFixture;

TEST_F(PLP_Test, PLP) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_PLP);
    bus.Write(0x4001, INS_STP);

    cpu.SP = 0x01FE;

    bus.Write(0x01FF, 0xEF);

    cpu.Execute(bus);

    EXPECT_TRUE(cpu.C);
    EXPECT_TRUE(cpu.Z);
    EXPECT_TRUE(cpu.I);
    EXPECT_TRUE(cpu.D);
    EXPECT_TRUE(cpu.V);
    EXPECT_TRUE(cpu.N);

    EXPECT_EQ(cpu.SP, 0x01FF);
}