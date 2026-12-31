#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using CLI_Test = TestHelpers::CpuTestFixture;

TEST_F(CLI_Test, CLI_ClearsInterruptDisable) {
    cpu.I = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_CLI);
    bus.Write(0x4001, INS_STP);

    cpu.Execute(bus);

    EXPECT_FALSE(cpu.I);
}