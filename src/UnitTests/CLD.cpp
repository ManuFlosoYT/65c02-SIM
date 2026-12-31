#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using CLD_Test = TestHelpers::CpuTestFixture;

TEST_F(CLD_Test, CLD_ClearsDecimal) {
    cpu.D = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_CLD);
    bus.Write(0x4001, INS_STP);

    cpu.Execute(bus);

    EXPECT_FALSE(cpu.D);
}