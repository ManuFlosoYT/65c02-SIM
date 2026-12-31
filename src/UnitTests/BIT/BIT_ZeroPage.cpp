#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using BIT_ZeroPage_Test = TestHelpers::CpuTestFixture;

TEST_F(BIT_ZeroPage_Test, BIT_ZeroPage_SetsFlagsFromMemory) {
    cpu.A = 0xFF;
    cpu.N = 0;
    cpu.V = 0;
    cpu.Z = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_BIT_ZP);
    bus.Write(0x4001, 0x42);
    bus.Write(0x0042, 0xC0);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0xFF);
    EXPECT_TRUE(cpu.N);
    EXPECT_TRUE(cpu.V);
    EXPECT_FALSE(cpu.Z);
}

TEST_F(BIT_ZeroPage_Test, BIT_ZeroPage_SetsZeroFlag) {
    cpu.A = 0x01;
    cpu.Z = 0;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_BIT_ZP);
    bus.Write(0x4001, 0x42);
    bus.Write(0x0042, 0xFE);
    // Mem also has N=1 (bit 7) and V=1 (bit 6)
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_TRUE(cpu.Z);
    EXPECT_TRUE(cpu.N);
    EXPECT_TRUE(cpu.V);
}