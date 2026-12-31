#include <gtest/gtest.h>
#include "UnitTests/TestHelpers/CpuTestFixture.h"

#include "Hardware/CPU/CPU.h"
#include "Hardware/CPU/Instructions/InstructionSet.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

using SBC_Decimal_Test = TestHelpers::CpuTestFixture;

TEST_F(SBC_Decimal_Test, SBC_Decimal_Simple) {
    cpu.A = 0x10;
    cpu.D = 1;
    cpu.C = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_SBC_IM);
    bus.Write(0x4001, 0x05);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0x05);
    EXPECT_TRUE(cpu.C);
}

TEST_F(SBC_Decimal_Test, SBC_Decimal_Borrow) {
    // BCD decimal borrow: 5 - 6 = 99 with borrow (C=0)
    cpu.A = 0x05;
    cpu.D = 1;
    cpu.C = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_SBC_IM);
    bus.Write(0x4001, 0x06);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0x99);
    EXPECT_FALSE(cpu.C);
}

TEST_F(SBC_Decimal_Test, SBC_Decimal_ZeroAndNegativeFlags) {
    cpu.A = 0x50;
    cpu.D = 1;
    cpu.C = 1;

    bus.WriteDirect(0xFFFC, 0x00);
    bus.WriteDirect(0xFFFD, 0x40);
    bus.Write(0x4000, INS_SBC_IM);
    bus.Write(0x4001, 0x50);
    bus.Write(0x4002, INS_STP);

    cpu.Execute(bus);

    EXPECT_EQ(cpu.A, 0x00);
    EXPECT_TRUE(cpu.C);
    EXPECT_TRUE(cpu.Z);
    EXPECT_FALSE(cpu.N);
}
