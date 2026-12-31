#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using STZ_ZeroPageX_Test = TestHelpers::CpuTestFixture;

TEST_F(STZ_ZeroPageX_Test, STZ_ZeroPageX_ExecutesCorrectly) {
    cpu.PC = 0xFFFC;
    cpu.X = 0x04;
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_STZ_ZPX);
    bus.Write(0x4001, 0x20);
    bus.Write(0x4002, INS_STP);

    bus.Write(0x0024, 0xBB);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0024), 0x00);
    EXPECT_EQ(cpu.PC, 0x4003);
}

TEST_F(STZ_ZeroPageX_Test, STZ_ZeroPageX_Wrapping) {
    cpu.PC = 0xFFFC;
    cpu.X = 0xFF;
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_STZ_ZPX);
    bus.Write(0x4001, 0x80);
    bus.Write(0x4002, INS_STP);

    bus.Write(0x007F, 0xCC);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x007F), 0x00);
    EXPECT_EQ(cpu.PC, 0x4003);
}