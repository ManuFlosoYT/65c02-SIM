#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using STA_IndirectX_Test = TestHelpers::CpuTestFixture;

TEST_F(STA_IndirectX_Test, STA_IndirectX) {
    cpu.A = 0x37;
    cpu.X = 0x04;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_STA_INDX);
    bus.Write(0x4001, 0x20);
    bus.Write(0x4002, INS_STP);

    bus.Write(0x0024, 0x74);
    bus.Write(0x0025, 0x20);

    bus.Write(0x2074, 0x00);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x2074), 0x37);
    EXPECT_EQ(cpu.A, 0x37);
    EXPECT_FALSE(cpu.Z);
    EXPECT_FALSE(cpu.N);
}