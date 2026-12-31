#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using STY_ZeroPage_Test = TestHelpers::CpuTestFixture;

TEST_F(STY_ZeroPage_Test, STY_ZeroPage) {
    cpu.Y = 0x37;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_STY_ZP);
    bus.Write(0x4001, 0x42);
    bus.Write(0x4002, INS_STP);

    bus.Write(0x0042, 0x00);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0042), 0x37);
    EXPECT_EQ(cpu.Y, 0x37);
    EXPECT_FALSE(cpu.Z);
    EXPECT_FALSE(cpu.N);
}