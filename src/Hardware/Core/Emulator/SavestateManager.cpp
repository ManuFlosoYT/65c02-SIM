#include "Hardware/Core/Emulator/SavestateManager.h"

#include <array>
#include <atomic>
#include <span>
#include <utility>

#include "Hardware/Core/Console.h"
#include "Hardware/Core/Emulator/EmulationEngine.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/TerminalSession.h"

namespace Core {

namespace {

struct CPUSerializable final : public Hardware::ISerializable {
    explicit CPUSerializable(Hardware::CPU& target) noexcept : cpu(target) {}
    bool SaveState(std::ostream& out) const override { return cpu.SaveState(out); }
    bool LoadState(std::istream& inStream) override { return cpu.LoadState(inStream); }
    Hardware::CPU& cpu;
};

std::array<Hardware::ISerializable*, 13> MakeComponents(HardwareRig& rig, CPUSerializable& cpuAdapter) {
    return {
        &rig.bus,
        &cpuAdapter,
        &rig.ram,
        &rig.rom,
        &rig.via,
        &rig.sid,
        &rig.acia,
        &rig.sdcard,
        &rig.esp8266,
        &rig.lcd,
        &rig.gpu,
        &rig.microDosGpu,
        &Console::DefaultSession(),
    };
}

}  // namespace

SavestateManager::SavestateManager(HardwareRig& rig, EmulationEngine& engine,
                                   std::function<void()> onResetHardware)
    : rig(rig), engine(engine), onResetHardware(std::move(onResetHardware)) {
    scratchBuffer.reserve(131072);
}

bool SavestateManager::SaveComponentsState(std::ostream& stateStream) {
    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);
    for (auto* component : components) {
        if (!component->SaveState(stateStream)) {
            return false;
        }
    }
    return true;
}

void SavestateManager::SaveInternalState(std::ostream& stateStream) {
    SavestateFormat::SaveInternalState(stateStream, rig, engine.GetTargetIPS(), engine.IsAutoReloadEnabled());
}

bool SavestateManager::SaveState(std::string_view filename) {
    engine.WaitUntilSafeToMutate();
    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);
    return SavestateFormat::SaveFile(filename, components, rig, engine.GetTargetIPS(), engine.IsAutoReloadEnabled());
}

bool SavestateManager::LoadState(std::string_view filename, bool forceLoad) {
    engine.WaitUntilSafeToMutate();
    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);

    int loadedTargetIps = engine.GetTargetIPS();
    bool loadedAutoReload = engine.IsAutoReloadEnabled();
    const bool ok = SavestateFormat::LoadFile(
        filename, forceLoad, components, rig, loadedTargetIps, loadedAutoReload,
        lastLoadResult, lastLoadVersion, onResetHardware);
    if (!ok) {
        return false;
    }

    engine.SetTargetIPS(loadedTargetIps);
    engine.SetAutoReload(loadedAutoReload);
    engine.SetHalted(false);
    rig.interrupts.RefreshPendingFlag(rig.via, rig.acia);
    return true;
}

void SavestateManager::Rewind() {
    engine.WaitUntilSafeToMutate();
    uint64_t cycles = 0;
    uint64_t instructions = 0;
    if (!rewindHistory.PopRewind(scratchBuffer, cycles, instructions)) {
        return;
    }

    rig.totalCycles.store(cycles, std::memory_order_relaxed);
    rig.totalInstructions.store(instructions, std::memory_order_relaxed);

    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);
    int loadedTargetIps = engine.GetTargetIPS();
    bool loadedAutoReload = engine.IsAutoReloadEnabled();
    if (SavestateFormat::LoadFromBuffer(std::span<char>(scratchBuffer.data(), scratchBuffer.size()),
                                        components, rig, loadedTargetIps, loadedAutoReload)) {
        engine.SetTargetIPS(loadedTargetIps);
        engine.SetAutoReload(loadedAutoReload);
    }
    engine.SetHalted(false);
    rig.interrupts.RefreshPendingFlag(rig.via, rig.acia);
}

bool SavestateManager::LoadComponentsState(std::istream& stateStream) {
    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);
    for (auto* component : components) {
        if (!component->LoadState(stateStream)) {
            return false;
        }
    }
    return true;
}

bool SavestateManager::LoadInternalState(std::istream& stateStream) {
    int loadedTargetIps = engine.GetTargetIPS();
    bool loadedAutoReload = engine.IsAutoReloadEnabled();
    if (!SavestateFormat::LoadInternalState(stateStream, rig, loadedTargetIps, loadedAutoReload)) {
        return false;
    }
    engine.SetTargetIPS(loadedTargetIps);
    engine.SetAutoReload(loadedAutoReload);
    return true;
}

void SavestateManager::SaveStateToBuffer() {
    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);
    if (!SavestateFormat::SaveToBuffer(scratchBuffer, components, rig, engine.GetTargetIPS(),
                                       engine.IsAutoReloadEnabled())) {
        return;
    }

    const uint64_t currentCycles = rig.totalCycles.load(std::memory_order_relaxed);
    const uint64_t currentInstructions = rig.totalInstructions.load(std::memory_order_relaxed);

    rewindHistory.PushState(scratchBuffer, currentCycles, currentInstructions);
}

void SavestateManager::CapturePreStepSnapshot() {
    CPUSerializable cpuAdapter{rig.cpu};
    const auto components = MakeComponents(rig, cpuAdapter);
    if (!SavestateFormat::SaveToBuffer(scratchBuffer, components, rig, engine.GetTargetIPS(),
                                       engine.IsAutoReloadEnabled())) {
        return;
    }

    const uint64_t currentCycles = rig.totalCycles.load(std::memory_order_relaxed);
    const uint64_t currentInstructions = rig.totalInstructions.load(std::memory_order_relaxed);

    rewindHistory.PushPreStepState(scratchBuffer, currentCycles, currentInstructions);
}

void SavestateManager::OnSliceStep() {
    if (rewindHistory.ShouldCaptureOnSlice()) {
        SaveStateToBuffer();
    }
}

}  // namespace Core
