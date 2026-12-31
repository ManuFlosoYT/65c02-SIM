#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using BMI_Test = TestHelpers::CpuTestFixture;


TEST_F(BMI_Test, BMI_NoBranch_NegativeClear) {
    cpu.N = 0;
    cpu.PC = 0x1000;

    bus.Write(0x1000, INS_BMI);
    bus.Write(0x1001, 0x05);
    bus.Write(0x1002, INS_STP);

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x10);
    cpu.Execute(bus);

    EXPECT_EQ(cpu.PC, 0x1003);
}

TEST_F(BMI_Test, BMI_Branch_NegativeSet) {
    cpu.N = 1;
    cpu.PC = 0x1000;

    bus.Write(0x1000, INS_BMI);
    bus.Write(0x1001, 0x05);
    bus.Write(0x1007, INS_STP);

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x10);
    cpu.Execute(bus);

    EXPECT_EQ(cpu.PC, 0x1008);
}