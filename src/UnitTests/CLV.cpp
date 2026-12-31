#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using CLV_Test = TestHelpers::CpuTestFixture;

TEST_F(CLV_Test, CLV_ClearsOverflow) {
    cpu.V = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_CLV);
    bus.Write(0x4001, INS_STP);

    cpu.Execute(bus);

    EXPECT_FALSE(cpu.V);
}