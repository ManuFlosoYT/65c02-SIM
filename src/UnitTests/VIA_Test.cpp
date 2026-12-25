#include "Hardware/Comm/VIA.h"

#include <gtest/gtest.h>

#include <sstream>
#include <string>

#include "Hardware/Core/Bus.h"
#include "Hardware/Memory/RAM.h"

using namespace Hardware;

class VIA_Test : public ::testing::Test {
protected:
    Bus bus;
    RAM ram{0x10000};
    VIA via;

    void SetUp() override {
        bus.RegisterDevice(0x0000, 0xFFFF, &ram, true, false);
        bus.RegisterDevice(0x6000, 0x600F, &via, true, true);
        via.Reset();
    }
};

TEST_F(VIA_Test, RegisterReadWrite) {
    bus.Write(DDRB, 0xFF);
    EXPECT_EQ(via.GetDDRB(), 0xFF);
    EXPECT_EQ(bus.Read(DDRB), 0xFF);

    bus.Write(PORTB, 0x55);
    EXPECT_EQ(via.GetPortB(), 0x55);
    EXPECT_EQ(bus.Read(PORTB), 0x55);

    bus.Write(DDRB, 0xF0);
    via.SetInputB(0x05);
    bus.Write(PORTB, 0xAA);

    EXPECT_EQ(via.GetPortB(), 0xA5);
    EXPECT_EQ(bus.Read(PORTB), 0xA5);
}

TEST_F(VIA_Test, ShiftRegister_ShiftIn_Phi2) {
    bus.Write(ACR, 0x08);

    // W65C22 Mode 2: Shift in on PHI2 clock

    via.SetCB2(true);

    bus.Read(VIA_SR);

    for (int i = 0; i < 8; i++) via.Clock();

    EXPECT_TRUE(bus.Read(IFR) & 0x04);
    EXPECT_EQ(bus.Read(VIA_SR), 0xFF);
}

TEST_F(VIA_Test, PulseCounting_T2) {
    bus.Write(ACR, 0x20);

    bus.Write(T2C_L, 0x02);
    bus.Write(T2C_H, 0x00);

    EXPECT_FALSE(via.isIRQAsserted());

    via.Clock();
    via.Clock();

    via.SetInputB(0x40);
    via.SetInputB(0x00);

    via.SetInputB(0x40);
    via.SetInputB(0x00);

    via.SetInputB(0x40);
    via.SetInputB(0x00);

    EXPECT_TRUE(bus.Read(IFR) & 0x20);
}

TEST_F(VIA_Test, Timer1_OneShot) {
    bus.Write(T1C_L, 0x10);
    EXPECT_EQ(via.GetT1L_L(), 0x10);

    bus.Write(T1C_H, 0x00);

    EXPECT_FALSE(via.isIRQAsserted());

    for (int i = 0; i < 16; i++) {
        via.Clock();
        EXPECT_FALSE(via.isIRQAsserted())
            << "IRQ asserted prematurely at cycle " << i;
    }

    via.Clock();
    EXPECT_EQ(bus.Read(IFR) & 0x40, 0x40);
}

TEST_F(VIA_Test, InterruptEnable) {
    bus.Write(IER, 0x80 | 0x40);
    EXPECT_EQ(bus.Read(IER) & 0x40, 0x40);

    bus.Write(ACR, 0x00);
    bus.Write(T1C_L, 0x01);
    bus.Write(T1C_H, 0x00);

    via.Clock();
    via.Clock();

    EXPECT_TRUE(via.isIRQAsserted());

    bus.Write(IER, 0x00 | 0x40);
    EXPECT_EQ(bus.Read(IER) & 0x40, 0x00);

    EXPECT_FALSE(via.isIRQAsserted());
}

TEST_F(VIA_Test, BulkClockAndSafeSkipEquivalence) {
    VIA stepVia;
    VIA bulkVia;
    stepVia.Reset();
    bulkVia.Reset();

    auto configure = [](VIA& v) {
        v.Write(0x0E, 0xC0 | 0x20);  // Enable T1 and T2 interrupts
        v.Write(0x0B, 0x40);         // T1 free-running, T2 timed one-shot
        v.Write(0x04, 0x25);
        v.Write(0x05, 0x00);
        v.Write(0x08, 0x10);
        v.Write(0x09, 0x00);
    };
    configure(stepVia);
    configure(bulkVia);

    const uint32_t safeSkip = bulkVia.GetSafeSkipCycles();
    ASSERT_GT(safeSkip, 0U);
    ASSERT_EQ(safeSkip, 0x10U);

    for (uint32_t i = 0; i < safeSkip; ++i) {
        stepVia.Clock();
    }
    bulkVia.Clock(safeSkip);

    auto serialize = [](const VIA& v) {
        std::ostringstream out(std::ios::binary);
        EXPECT_TRUE(v.SaveState(out));
        return out.str();
    };

    // Repeated ReadDirect must reflect effective counters without mutating pendingCycles
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(bulkVia.ReadDirect(0x04), stepVia.ReadDirect(0x04));
        EXPECT_EQ(bulkVia.ReadDirect(0x05), stepVia.ReadDirect(0x05));
        EXPECT_EQ(bulkVia.ReadDirect(0x08), stepVia.ReadDirect(0x08));
        EXPECT_EQ(bulkVia.ReadDirect(0x09), stepVia.ReadDirect(0x09));
    }
    EXPECT_EQ(serialize(bulkVia), serialize(stepVia));
    EXPECT_EQ(bulkVia.isIRQAsserted(), stepVia.isIRQAsserted());

    // Advance past both T2 and T1 underflows in one bulk step
    for (uint32_t i = 0; i < 120U; ++i) {
        stepVia.Clock();
    }
    bulkVia.Clock(120U);

    EXPECT_EQ(bulkVia.ReadDirect(0x04), stepVia.ReadDirect(0x04));
    EXPECT_EQ(bulkVia.ReadDirect(0x05), stepVia.ReadDirect(0x05));
    EXPECT_EQ(bulkVia.ReadDirect(0x08), stepVia.ReadDirect(0x08));
    EXPECT_EQ(bulkVia.ReadDirect(0x09), stepVia.ReadDirect(0x09));
    EXPECT_EQ(bulkVia.ReadDirect(0x0D), stepVia.ReadDirect(0x0D));
    EXPECT_EQ(bulkVia.isIRQAsserted(), stepVia.isIRQAsserted());
    EXPECT_EQ(serialize(bulkVia), serialize(stepVia));
}

TEST_F(VIA_Test, ShiftRegisterModesBehavior) {
    // Modes 0, 3, and 7 must not trap in per-cycle SLOW_SR_ACTIVE polling
    for (Byte mode : {Byte{0}, Byte{3}, Byte{7}}) {
        via.Reset();
        via.Write(0x0B, static_cast<Byte>(mode << 2U));
        via.Write(0x0A, 0xA5);
        EXPECT_EQ(via.GetSafeSkipCycles(), UINT32_MAX) << "mode " << static_cast<int>(mode);
        via.Clock(100U);
        EXPECT_EQ(via.ReadDirect(0x0D) & 0x04U, 0U) << "mode " << static_cast<int>(mode);
    }

    // Modes 3 and 7 advance on external CB1 edges
    for (Byte mode : {Byte{3}, Byte{7}}) {
        via.Reset();
        via.Write(0x0B, static_cast<Byte>(mode << 2U));
        via.SetCB2(true);
        via.Write(0x0A, 0xB4);
        for (int bit = 0; bit < 8; ++bit) {
            via.SetCB1(false);
            via.SetCB1(true);
        }
        EXPECT_NE(via.ReadDirect(0x0D) & 0x04U, 0U) << "mode " << static_cast<int>(mode);
    }

    // Modes 2 and 6 shift every PHI2 cycle
    for (Byte mode : {Byte{2}, Byte{6}}) {
        via.Reset();
        via.Write(0x0B, static_cast<Byte>(mode << 2U));
        via.Write(0x0A, 0x5A);
        EXPECT_EQ(via.GetSafeSkipCycles(), 0U) << "mode " << static_cast<int>(mode);
        via.Clock(8U);
        EXPECT_NE(via.ReadDirect(0x0D) & 0x04U, 0U) << "mode " << static_cast<int>(mode);
    }

    // Modes 1, 4, and 5 advance on T2 underflows
    for (Byte mode : {Byte{1}, Byte{4}, Byte{5}}) {
        via.Reset();
        via.Write(0x0B, static_cast<Byte>(mode << 2U));
        via.Write(0x08, 0x02);
        via.Write(0x09, 0x00);
        via.Write(0x0A, 0x81);
        const uint32_t skip = via.GetSafeSkipCycles();
        EXPECT_GT(skip, 0U) << "mode " << static_cast<int>(mode);
        EXPECT_LT(skip, UINT32_MAX) << "mode " << static_cast<int>(mode);

        for (int shift = 0; shift < 8; ++shift) {
            via.Clock(4U);
        }
        EXPECT_NE(via.ReadDirect(0x0D) & 0x04U, 0U) << "mode " << static_cast<int>(mode);
        EXPECT_EQ(via.GetShiftRegister().sr_active, mode == 4) << "mode " << static_cast<int>(mode);
    }
}
