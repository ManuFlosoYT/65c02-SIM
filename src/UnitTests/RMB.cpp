#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using RMB_Test = TestHelpers::CpuTestFixture;

TEST_F(RMB_Test, RMB0_ClearsBit0) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB0);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xFE);
}

TEST_F(RMB_Test, RMB1_ClearsBit1) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB1);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xFD);
}

TEST_F(RMB_Test, RMB2_ClearsBit2) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB2);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xFB);
}

TEST_F(RMB_Test, RMB3_ClearsBit3) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB3);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xF7);
}

TEST_F(RMB_Test, RMB4_ClearsBit4) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB4);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xEF);
}

TEST_F(RMB_Test, RMB5_ClearsBit5) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB5);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xDF);
}

TEST_F(RMB_Test, RMB6_ClearsBit6) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB6);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0xBF);
}

TEST_F(RMB_Test, RMB7_ClearsBit7) {
    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_RMB7);
    bus.Write(0x4001, 0x10);
    bus.Write(0x4002, INS_STP);
    bus.Write(0x0010, 0xFF);

    cpu.Execute(bus);

    EXPECT_EQ(bus.ReadDirect(0x0010), 0x7F);
}