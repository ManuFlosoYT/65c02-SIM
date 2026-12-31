#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using SEI_Test = TestHelpers::CpuTestFixture;

TEST_F(SEI_Test, SEI_SetsInterruptDisable) {
    cpu.I = 0;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_SEI);
    bus.Write(0x4001, INS_STP);

    cpu.Execute(bus);

    EXPECT_TRUE(cpu.I);
}