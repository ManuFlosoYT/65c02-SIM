#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using BVC_Test = TestHelpers::CpuTestFixture;


TEST_F(BVC_Test, BVC_NoBranch_OverflowSet) {
    cpu.V = 1;
    cpu.PC = 0x1000;

    bus.Write(0x1000, INS_BVC);
    bus.Write(0x1001, 0x05);
    bus.Write(0x1002, INS_STP);

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x10);
    cpu.Execute(bus);

    EXPECT_EQ(cpu.PC, 0x1003);
}

TEST_F(BVC_Test, BVC_Branch_OverflowClear) {
    cpu.V = 0;
    cpu.PC = 0x1000;

    bus.Write(0x1000, INS_BVC);
    bus.Write(0x1001, 0x05);
    bus.Write(0x1007, INS_STP);

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x10);
    cpu.Execute(bus);

    EXPECT_EQ(cpu.PC, 0x1008);
}