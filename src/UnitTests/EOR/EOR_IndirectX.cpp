#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using EOR_IndirectX_Test = TestHelpers::CpuTestFixture;

TEST_F(EOR_IndirectX_Test, EOR_IndirectX) {
    cpu.X = 0x04;
    cpu.A = 0xFF;
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_EOR_INDX);
    bus.Write(0x4001,
              0x02);
    bus.Write(0x0006, 0x00);
    bus.Write(0x0007, 0x80);
    bus.WriteDirect(0x8000, 0x0F);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0xF0);
    EXPECT_FALSE(cpu.Z);
    EXPECT_TRUE(cpu.N);
}