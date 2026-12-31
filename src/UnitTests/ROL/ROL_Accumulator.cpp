#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using ROL_Accumulator_Test = TestHelpers::CpuTestFixture;


TEST_F(ROL_Accumulator_Test, ROL_Accumulator_Rotate) {
    cpu.A = 0x80;
    cpu.C = 0;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_ROL_A);
    bus.Write(0x4001, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0x00);
    EXPECT_TRUE(cpu.C);
    EXPECT_TRUE(cpu.Z);
    EXPECT_FALSE(cpu.N);
}

TEST_F(ROL_Accumulator_Test, ROL_Accumulator_NoCarryOut) {
    // 0100 0000 (0x40) -> 1000 0000 (0x80) | Old Carry (1) = 1000 0001 (0x81).
    // Carry Out = Old Bit 7 (0).
    cpu.A = 0x40;
    cpu.C = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_ROL_A);
    bus.Write(0x4001, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0x81);
    EXPECT_FALSE(cpu.C);
    EXPECT_FALSE(cpu.Z);
    EXPECT_TRUE(cpu.N);
}