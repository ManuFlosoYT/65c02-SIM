#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using ASL_ZeroPageX_Test = TestHelpers::CpuTestFixture;

TEST_F(ASL_ZeroPageX_Test, ASL_ZeroPageX) {
    cpu.X = 0x05;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_ASL_ZPX);
    bus.Write(0x4001, 0x42);
    bus.Write(0x0047, 0x01);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0047), 0x02);
}