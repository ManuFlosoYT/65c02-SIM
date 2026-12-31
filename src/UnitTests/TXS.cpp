#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/Core/Bus.h"
#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using TXS_Test = TestHelpers::CpuTestFixture;

TEST_F(TXS_Test, TXS) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_TXS);
    bus.Write(0x4001, INS_STP);

    cpu.X = 0x80;
    cpu.SP = 0x01FF;


    cpu.Execute(bus);

    EXPECT_EQ(cpu.SP, 0x0180);
}