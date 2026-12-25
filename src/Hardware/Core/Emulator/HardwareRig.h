#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include "Hardware/Audio/SID.h"
#include "Hardware/CPU/CPU.h"
#include "Hardware/Comm/ACIA.h"
#include "Hardware/Comm/ESP8266/ESP8266.h"
#include "Hardware/Comm/VIA.h"
#include "Hardware/Core/BreakpointManager.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Core/Cartridge.h"
#include "Hardware/Core/Emulator/InterruptController.h"
#include "Hardware/Core/Emulator/SerialIOBridge.h"
#include "Hardware/Core/LogicAnalyzer.h"
#include "Hardware/Core/SubroutineProfiler.h"
#include "Hardware/Memory/RAM.h"
#include "Hardware/Memory/ROM.h"
#include "Hardware/Storage/SDCard.h"
#include "Hardware/Video/GPU.h"
#include "Hardware/Video/LCD.h"
#include "Hardware/Video/MicroDosGPU.h"

namespace Core {

enum class GpuMode : uint8_t { None, Standard, MicroDos };

struct HardwareRig {
    HardwareRig() = default;
    ~HardwareRig() = default;
    HardwareRig(const HardwareRig&) = delete;
    HardwareRig& operator=(const HardwareRig&) = delete;
    HardwareRig(HardwareRig&&) = delete;
    HardwareRig& operator=(HardwareRig&&) = delete;

    // Hot block: cache-line isolated to prevent false sharing between emulation and UI threads
    alignas(64) Hardware::CPU cpu;
    alignas(64) InterruptController interrupts;
    alignas(64) Hardware::VIA via;
    alignas(64) Hardware::ACIA acia;
    alignas(64) SerialIOBridge serialBridge;
    alignas(64) Hardware::SID sid;
    Hardware::GPU gpu;
    Hardware::MicroDosGPU microDosGpu;
    Hardware::Bus bus;

    // Emu-hot config and step counters isolated from UI-read atomics
    alignas(64) uint64_t lastStepCpuCycles = 0;
    uint64_t lastStepGpuCycles = 0;
    int lastAppliedSidIps = 0;
    bool sidEnabled = true;
    bool gpuEnabled = false;
    bool lcdEnabled = true;
    bool sidEnabledOverride = false;
    bool watchpointWriteHookInstalled = false;

    // UI-read atomics on their own cache line
    alignas(64) std::atomic<Hardware::GPU*> activeGpu{&gpu};
    std::atomic<bool> logicAnalyzerEnabled{false};
    std::atomic<bool> rasterBeamSlowMotion{false};
    std::atomic<uint64_t> totalCycles{0};
    std::atomic<uint64_t> totalInstructions{0};

    // Cold block
    Hardware::RAM ram;
    Hardware::ROM rom;
    Hardware::LCD lcd;
    Hardware::SDCard sdcard;
    Hardware::ESP8266 esp8266;
    Hardware::BreakpointManager breakpointManager;
    Hardware::LogicAnalyzer logicAnalyzer;
    Hardware::SubroutineProfiler subroutineProfiler;
    bool espEnabled = false;
    bool sdEnabled = false;
    std::string currentBinPath;
    Cartridge cartridge;

    [[nodiscard]] GpuMode GetActiveGpuMode() const noexcept {
        if (!gpuEnabled) {
            return GpuMode::None;
        }
        return (activeGpu.load(std::memory_order_relaxed) == &microDosGpu) ? GpuMode::MicroDos : GpuMode::Standard;
    }

    void PublishActiveGpuFrame() noexcept {
        activeGpu.load(std::memory_order_relaxed)->PublishFrameIfDirty();
    }

    void EnsureWatchpointWriteHook() {
        const bool hasWatchpoints = breakpointManager.HasWatchpointsFast();
        if (hasWatchpoints && !watchpointWriteHookInstalled) {
            bus.SetWatchpointTarget(&breakpointManager);
            watchpointWriteHookInstalled = true;
            return;
        }

        if (!hasWatchpoints && watchpointWriteHookInstalled) {
            bus.SetWatchpointTarget(nullptr);
            watchpointWriteHookInstalled = false;
            return;
        }
    }

    void HandleVIAPortB(Hardware::Byte val) {
        if (lcdEnabled) {
            lcd.Update(val);
        }
    }

    void HandleSerialInput(int ips) {
        serialBridge.ProcessSerialInput(acia, ips, interrupts.PendingAnyAtomic(), &esp8266);
    }
};

}  // namespace Core
