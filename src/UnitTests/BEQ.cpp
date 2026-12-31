#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using BEQ_Test = TestHelpers::CpuTestFixture;


TEST_F(BEQ_Test, BEQ_NoBranch_ZeroClear) {
    cpu.Z = 0;
    cpu.PC = 0x1000;

    bus.Write(0x1000, INS_BEQ);
    bus.Write(0x1001, 0x05);
    bus.Write(0x1002, INS_STP);

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x10);
    cpu.Execute(bus);

    EXPECT_EQ(cpu.PC, 0x1003);
}

TEST_F(BEQ_Test, BEQ_Branch_ZeroSet) {
    cpu.Z = 1;
    cpu.PC = 0x1000;

    bus.Write(0x1000, INS_BEQ);
    bus.Write(0x1001, 0x05);
    bus.Write(0x1007, INS_STP);

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x10);
    cpu.Execute(bus);

    EXPECT_EQ(cpu.PC, 0x1008);
}