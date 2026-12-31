#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using PHP_Test = TestHelpers::CpuTestFixture;

TEST_F(PHP_Test, PHP) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_PHP);
    bus.Write(0x4001, INS_STP);

    cpu.C = 1;
    cpu.Z = 1;
    cpu.N = 1;
    cpu.V = 1;
    cpu.D = 1;
    cpu.I = 1;
    cpu.B = 0;

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x01FF), 0xFF);
    EXPECT_EQ(cpu.SP, 0x01FE);
}