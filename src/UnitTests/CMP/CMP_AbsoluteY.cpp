#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using CMP_AbsoluteY_Test = TestHelpers::CpuTestFixture;

TEST_F(CMP_AbsoluteY_Test, CMP_AbsoluteY) {
    cpu.A = 0x05;
    cpu.Y = 0x01;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_CMP_ABSY);
    bus.Write(0x4001, 0x80);
    bus.Write(0x4002, 0x44);
    bus.Write(0x4481, 0x05);
    bus.Write(0x4003, INS_STP);

    cpu.Execute(bus);

    EXPECT_TRUE(cpu.Z);
    EXPECT_TRUE(cpu.C);
}