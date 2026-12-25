#include "Hardware/Core/Emulator/Emulator.h"

#include <gtest/gtest.h>

#include "Hardware/Audio/SID.h"
#include "Hardware/Comm/VIA.h"

using namespace Core;

class System_WAI_Threading_Test : public ::testing::Test {
public:
    Emulator emulator;

    void SetUp() override {
        std::string errorMsg;
        emulator.InitFromMemory({}, "", errorMsg);
        
        
        emulator.GetROM().WriteDirect(0x7FFC, 0x00);
        emulator.GetROM().WriteDirect(0x7FFD, 0x10);
        
        emulator.GetMem().Write(0x1000, 0xCB);
        emulator.GetMem().Write(0x1001, 0xE8);
        emulator.GetMem().Write(0x1002, 0x4C);
        emulator.GetMem().Write(0x1003, 0x02);
        emulator.GetMem().Write(0x1004, 0x10);
        
        emulator.GetROM().WriteDirect(0x7FFE, 0x10);
        emulator.GetROM().WriteDirect(0x7FFF, 0x10);
        emulator.GetMem().Write(0x1010, 0x40);
        
        emulator.Reset();
    }
};

TEST_F(System_WAI_Threading_Test, WAISuspendedUntilInterrupt) {
    auto& cpu = emulator.GetCPU();
    cpu.SetCycleAccurate(false);
    cpu.X = 0;
    
    emulator.Step<false>();
    
    EXPECT_TRUE(cpu.waiting);
    EXPECT_EQ(cpu.X, 0);
    
    emulator.Step<false>();
    EXPECT_TRUE(cpu.waiting);
    EXPECT_EQ(cpu.X, 0);
    
    emulator.TriggerIRQ();
    
    emulator.Step<false>(); 
    
    EXPECT_FALSE(cpu.waiting);
    
    emulator.Step<false>();
    
    EXPECT_EQ(cpu.PC, 0x1001);
    
    emulator.Step<false>();
    
    EXPECT_EQ(cpu.X, 1);
}

TEST_F(System_WAI_Threading_Test, StepBatchEquivalenceWithStandardGpuVIAAndSID) {
    auto prepare = [](Emulator& emu) {
        std::string err;
        ASSERT_TRUE(emu.InitFromMemory({}, "", err));
        emu.SetRewindSnapshotsEnabled(false);
        emu.SetGPUEnabled(true);
        emu.SetSIDEnabled(true);
        emu.SetCycleAccurate(true);

        // Reset vector -> $1000, IRQ vector -> $1010
        emu.GetROM().WriteDirect(0x7FFC, 0x00);
        emu.GetROM().WriteDirect(0x7FFD, 0x10);
        emu.GetROM().WriteDirect(0x7FFE, 0x10);
        emu.GetROM().WriteDirect(0x7FFF, 0x10);
        emu.Reset();

        // Write RAM program after Reset so power-on clear does not overwrite it with BRK
        // $1000: LDA #$42; INX; WAI; INX; JMP $1005  |  $1010: RTI
        emu.GetMem().Write(0x1000, 0xA9);
        emu.GetMem().Write(0x1001, 0x42);
        emu.GetMem().Write(0x1002, 0xE8);
        emu.GetMem().Write(0x1003, 0xCB);
        emu.GetMem().Write(0x1004, 0xE8);
        emu.GetMem().Write(0x1005, 0x4C);
        emu.GetMem().Write(0x1006, 0x05);
        emu.GetMem().Write(0x1007, 0x10);
        emu.GetMem().Write(0x1010, 0x40);

        auto& via = emu.GetVIA();
        via.Write(0x0E, 0xC0);  // Enable T1 IRQ
        via.Write(0x0B, 0x00);  // T1 one-shot
        via.Write(0x04, 0x40);
        via.Write(0x05, 0x00);

        auto& sid = emu.GetSID();
        sid.EnableSound(true);
        sid.SetEmulationPaused(false);
        sid.Write(0x00, 0x10);
        sid.Write(0x01, 0x20);
        sid.Write(0x05, 0x00);
        sid.Write(0x06, 0xF0);
        sid.Write(0x04, 0x11);
        sid.Write(0x18, 0x0F);
    };

    Emulator singleEmu;
    Emulator batchEmu;
    prepare(singleEmu);
    prepare(batchEmu);

    // Step until inside a multi-cycle instruction (remainingCycles > 0)
    int guard = 0;
    while (singleEmu.GetCPU().remainingCycles == 0 && guard < 10000) {
        singleEmu.Step<false>();
        batchEmu.Step<false>();
        ++guard;
    }
    ASSERT_GT(singleEmu.GetCPU().remainingCycles, 0);
    EXPECT_EQ(batchEmu.GetCPU().remainingCycles, singleEmu.GetCPU().remainingCycles);

    constexpr int kBatchSteps = 400;
    for (int i = 0; i < kBatchSteps; ++i) {
        singleEmu.Step<false>();
    }
    const int ran = batchEmu.StepBatch(kBatchSteps);
    EXPECT_EQ(ran, kBatchSteps);

    EXPECT_EQ(batchEmu.GetCPU().PC, singleEmu.GetCPU().PC);
    EXPECT_EQ(batchEmu.GetCPU().A, singleEmu.GetCPU().A);
    EXPECT_EQ(batchEmu.GetCPU().X, singleEmu.GetCPU().X);
    EXPECT_EQ(batchEmu.GetCPU().Y, singleEmu.GetCPU().Y);
    EXPECT_EQ(batchEmu.GetCPU().SP, singleEmu.GetCPU().SP);
    EXPECT_EQ(batchEmu.GetCPU().waiting, singleEmu.GetCPU().waiting);
    EXPECT_EQ(batchEmu.GetCPU().remainingCycles, singleEmu.GetCPU().remainingCycles);
    EXPECT_EQ(batchEmu.GetTotalCycles(), singleEmu.GetTotalCycles());
    EXPECT_EQ(batchEmu.GetTotalInstructions(), singleEmu.GetTotalInstructions());

    EXPECT_EQ(batchEmu.GetVIA().ReadDirect(0x04), singleEmu.GetVIA().ReadDirect(0x04));
    EXPECT_EQ(batchEmu.GetVIA().ReadDirect(0x05), singleEmu.GetVIA().ReadDirect(0x05));
    EXPECT_EQ(batchEmu.GetVIA().ReadDirect(0x0D), singleEmu.GetVIA().ReadDirect(0x0D));
    EXPECT_EQ(batchEmu.GetVIA().isIRQAsserted(), singleEmu.GetVIA().isIRQAsserted());

    EXPECT_EQ(batchEmu.GetSID().GetVoice(0).accumulator, singleEmu.GetSID().GetVoice(0).accumulator);
    EXPECT_EQ(batchEmu.GetSID().GetVoice(0).env.level, singleEmu.GetSID().GetVoice(0).env.level);
}
