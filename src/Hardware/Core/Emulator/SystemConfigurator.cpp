#include "Hardware/Core/Emulator/SystemConfigurator.h"

#include <array>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>

#include "Hardware/Core/Cartridge.h"
#include "Hardware/Core/Emulator/EmulationEngine.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/Emulator/SavestateManager.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/MemoryMap.h"

namespace Core {

namespace {

struct DeviceDescriptor {
    std::string_view name;
    void (*registerFn)(HardwareRig&, const DeviceConfig&, bool&);
};

constexpr std::array<DeviceDescriptor, 10> kCartridgeDevices{{
    {"RAM", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.ram, true, false, false);
     }},
    {"ROM", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.rom, true, false, false);
     }},
    {"ACIA", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.acia, true, true, false);
     }},
    {"VIA", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.via, true, true, false);
     }},
    {"SID", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         if (!rig.sidEnabledOverride) {
             rig.sidEnabled = rig.cartridge.config.sidEnabled.value_or(true);
         }
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.sid, rig.sidEnabled, true, false);
     }},
    {"ESP8266", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.esp8266,
                                rig.cartridge.config.espEnabled.value_or(rig.espEnabled), true, false);
     }},
    {"GPU", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.activeGpu.store(&rig.gpu, std::memory_order_relaxed);
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.gpu,
                                rig.cartridge.config.gpuEnabled.value_or(rig.gpuEnabled), true, false);
     }},
    {"microDOS-GPU", [](HardwareRig& rig, const DeviceConfig& dev, bool&) {
         rig.activeGpu.store(&rig.microDosGpu, std::memory_order_relaxed);
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.microDosGpu,
                                rig.cartridge.config.gpuEnabled.value_or(rig.gpuEnabled), true, false);
     }},
    {"LCD", [](HardwareRig& rig, const DeviceConfig&, bool&) {
         rig.bus.RegisterVirtualDevice(&rig.lcd, true);
         rig.lcdEnabled = true;
     }},
    {"SD Card", [](HardwareRig& rig, const DeviceConfig& dev, bool& sdCustomMapped) {
         rig.bus.RegisterDevice(dev.start, dev.end, &rig.sdcard,
                                rig.cartridge.config.sdEnabled.value_or(rig.sdEnabled), true, false);
         sdCustomMapped = true;
     }},
}};

}  // namespace

void SystemConfigurator::RegisterCartridgeDevice(HardwareRig& rig, const DeviceConfig& dev, bool& sdCustomMapped) {
    static_assert(kCartridgeDevices.size() == kSupportedCartridgeDevices.size());
    if (FindCartridgeDeviceSpec(dev.name) == nullptr) {
        throw std::runtime_error("Unsupported cartridge device: " + dev.name);
    }
    for (const auto& entry : kCartridgeDevices) {
        if (entry.name == dev.name) {
            entry.registerFn(rig, dev, sdCustomMapped);
            return;
        }
    }
    throw std::runtime_error("Unsupported cartridge device: " + dev.name);
}

bool SystemConfigurator::RegisterCartridgeLayout(HardwareRig& rig) {
    if (!rig.cartridge.loaded || rig.cartridge.busDevices.empty()) {
        return false;
    }

    if (!rig.sidEnabledOverride) {
        rig.sidEnabled = false;
    }
    bool sdCustomMapped = false;
    bool lcdCustomMapped = false;
    for (const auto& dev : rig.cartridge.busDevices) {
        if (dev.name == "LCD") {
            lcdCustomMapped = true;
        }
        RegisterCartridgeDevice(rig, dev, sdCustomMapped);
    }

    if (!sdCustomMapped) {
        rig.bus.RegisterDevice(Hardware::DefaultMap::SD_START, Hardware::DefaultMap::SD_END, &rig.sdcard,
                               rig.cartridge.config.sdEnabled.value_or(rig.sdEnabled), true, false);
    }

    if (!lcdCustomMapped) {
        rig.bus.RegisterVirtualDevice(&rig.lcd, true);
        rig.lcdEnabled = true;
    }

    rig.bus.RebuildDeviceMap();
    return true;
}

void SystemConfigurator::RegisterDefaultLayout(HardwareRig& rig) {
    rig.bus.RegisterDevice(Hardware::DefaultMap::RAM_START, Hardware::DefaultMap::RAM_END, &rig.ram, true, false,
                           false);
    rig.bus.RegisterDevice(Hardware::DefaultMap::ROM_START, Hardware::DefaultMap::ROM_END, &rig.rom, true, false,
                           false);
    rig.bus.RegisterDevice(Hardware::DefaultMap::ACIA_START, Hardware::DefaultMap::ACIA_END, &rig.acia, true, true,
                           false);
    rig.bus.RegisterDevice(Hardware::DefaultMap::VIA_START, Hardware::DefaultMap::VIA_END, &rig.via, true, true,
                           false);
    rig.bus.RegisterDevice(Hardware::DefaultMap::ESP_START, Hardware::DefaultMap::ESP_END, &rig.esp8266,
                           rig.cartridge.config.espEnabled.value_or(rig.espEnabled), true, false);
    rig.bus.RegisterDevice(Hardware::DefaultMap::SD_START, Hardware::DefaultMap::SD_END, &rig.sdcard,
                           rig.cartridge.config.sdEnabled.value_or(rig.sdEnabled), true, false);
    if (!rig.sidEnabledOverride) {
        rig.sidEnabled = rig.cartridge.config.sidEnabled.value_or(true);
    }
    rig.bus.RegisterDevice(Hardware::DefaultMap::SID_START, Hardware::DefaultMap::SID_END, &rig.sid,
                           rig.sidEnabled, true, false);
    rig.activeGpu.store(&rig.gpu, std::memory_order_relaxed);
    rig.bus.RegisterDevice(Hardware::DefaultMap::GPU_START, Hardware::DefaultMap::GPU_END, &rig.gpu,
                           rig.cartridge.config.gpuEnabled.value_or(rig.gpuEnabled), true, false);
    rig.bus.RegisterVirtualDevice(&rig.lcd, true);
    rig.lcdEnabled = true;
    rig.bus.RebuildDeviceMap();
}

void SystemConfigurator::ResetHardwareDevices(HardwareRig& rig) {
    if (rig.ram.IsPowerOnPattern()) {
        rig.ram.Reset();
    }
    rig.acia.Reset();
    rig.via.Reset();
    rig.sid.Reset();
    rig.gpu.Reset();
    rig.microDosGpu.Reset();
    rig.lcd.Reset();
    rig.sdcard.Reset();
    rig.esp8266.Reset();
    rig.PublishActiveGpuFrame();
}

void SystemConfigurator::LoadCartridgeVRAMIfPresent(HardwareRig& rig) {
    if (rig.cartridge.loaded && !rig.cartridge.vramData.empty()) {
        rig.activeGpu.load(std::memory_order_relaxed)->LoadVRAM(rig.cartridge.vramData);
    }
}

void SystemConfigurator::MountSDCardIfPresent(HardwareRig& rig) {
    if (rig.cartridge.loaded && !rig.cartridge.sdCardPath.empty()) {
        if (!rig.sdcard.IsMounted() || rig.sdcard.GetMountedPath() != rig.cartridge.sdCardPath) {
            rig.sdcard.Mount(rig.cartridge.sdCardPath);
        }
        return;
    }

    if (rig.currentBinPath.empty()) {
        return;
    }

    std::filesystem::path sdPath = rig.currentBinPath;
    sdPath.replace_extension(".sd");
    std::error_code ec;
    if (std::filesystem::exists(sdPath, ec) && !ec) {
        if (!rig.sdcard.IsMounted() || rig.sdcard.GetMountedPath() != sdPath.string()) {
            rig.sdcard.Mount(sdPath.string());
        }
    }
}

void SystemConfigurator::SetupHardware(HardwareRig& rig, EmulationEngine* engine,
                                       SavestateManager* savestateManager) {
    if (engine != nullptr) {
        if (engine->IsRunning() && std::this_thread::get_id() != engine->GetThreadId() &&
            !engine->IsActuallyPaused()) {
            engine->WaitUntilSafeToMutate();
        }
        engine->SetHalted(false);
    }
    rig.bus.ClearDevices();
    rig.bus.Init();
    rig.watchpointWriteHookInstalled = false;
    rig.lcdEnabled = false;
    rig.cpu.SetProfiler(&rig.subroutineProfiler);
    rig.subroutineProfiler.Reset();
    rig.cpu.Reset();
    rig.interrupts.Reset();
    rig.totalCycles = 0;
    rig.totalInstructions = 0;
    if (savestateManager != nullptr) {
        savestateManager->ClearRewindBuffer();
    }

    try {
        if (!RegisterCartridgeLayout(rig)) {
            RegisterDefaultLayout(rig);
        }
    } catch (const std::exception& e) {
        Core::Logger::Error("Exception during SetupHardware: {}", e.what());
        if (rig.cartridge.loaded) {
            rig.cartridge.loaded = false;
            SetupHardware(rig, engine, savestateManager);
            return;
        }
    }

    ResetHardwareDevices(rig);

    LoadCartridgeVRAMIfPresent(rig);
    MountSDCardIfPresent(rig);

    rig.via.SetPortBCallback([&rig](Hardware::Byte val) { rig.HandleVIAPortB(val); });
    rig.EnsureWatchpointWriteHook();
}

}  // namespace Core
