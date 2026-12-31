#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using CMP_IndirectX_Test = TestHelpers::CpuTestFixture;

TEST_F(CMP_IndirectX_Test, CMP_IndirectX) {
    cpu.X = 0x04;
    cpu.A = 0x05;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_CMP_INDX);
    bus.Write(0x4001, 0x02);
    bus.Write(0x0006, 0x00);
    bus.Write(0x0007, 0x80);
    bus.WriteDirect(0x8000, 0x05);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_TRUE(cpu.Z);
    EXPECT_TRUE(cpu.C);
}