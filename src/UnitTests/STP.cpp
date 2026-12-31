#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using STP_Test = TestHelpers::CpuTestFixture;

TEST_F(STP_Test, STP_HaltsExecution) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_STP);
    bus.Write(0x4001, INS_NOP);

    cpu.Execute(bus);


    EXPECT_EQ(cpu.PC, 0x4001);
}