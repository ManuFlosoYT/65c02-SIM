#include "Hardware/Core/Emulator/Emulator.h"

#include <algorithm>
#include <limits>
#include <utility>

#include "Hardware/Core/Emulator/ExecutionKernel.h"
#include "Hardware/Core/Emulator/RomImageLoader.h"
#include "Hardware/Core/Emulator/SystemConfigurator.h"
#include "Hardware/Core/Logger.h"

namespace Core {

Emulator::Emulator()
    : scriptEngine(*this),
      engine(
          rig,
          scriptEngine,
          [this] { savestateManager.OnSliceStep(); },
          [this](std::string_view msg) { SetError(msg); },
          [this](const std::string& binPath) {
              std::string errorMsg;
              Core::Logger::Info("Auto-reloading: {}", binPath);
              if (!Init(binPath, errorMsg)) {
                  Core::Logger::Error("Auto-reload failed: {}", errorMsg);
              }
          }),
      savestateManager(rig, engine, [this] { SetupHardware(); }) {
    SetOutputCallback(nullptr);
    rig.cpu.SetProfiler(&rig.subroutineProfiler);
    SetupHardware();
}

bool Emulator::Init(const std::string& bin, std::string& errorMsg) {
    return RomImageLoader::LoadFromFile(rig, bin, errorMsg, engine.GetFileWatcher(), [this] { SetupHardware(); });
}

bool Emulator::InitFromMemory(std::span<const uint8_t> data, const std::string& name, std::string& errorMsg) {
    return RomImageLoader::LoadFromMemory(rig, data, name, errorMsg, engine.GetFileWatcher(),
                                          [this] { SetupHardware(); });
}

int Emulator::Step() {
    const bool recordSnapshot =
        savestateManager.IsRewindSnapshotsEnabled() && (engine.IsPaused() || !engine.IsRunning());
    if (recordSnapshot) {
        savestateManager.CapturePreStepSnapshot();
    }

    rig.EnsureWatchpointWriteHook();

    const bool hooks = rig.bus.HasActiveHooks() ||
                       rig.logicAnalyzerEnabled.load(std::memory_order_relaxed);
    const int res = ExecutionKernel::StepInteractive(rig, engine.GetTargetIPS(), hooks);

    if (res != 0) {
        engine.HandleStop(res);
    }

    PublishActiveGpuFrame();

    if (recordSnapshot) {
        savestateManager.SaveStateToBuffer();
    }
    return res;
}

template <bool Debug>
int Emulator::Step() {
    return ExecutionKernel::StepOnce<Debug>(rig, engine.GetTargetIPS());
}

template int Emulator::Step<true>();
template int Emulator::Step<false>();

void Emulator::InjectKey(char key) {
    rig.serialBridge.InjectKey(key);
}

void Emulator::InjectText(std::string_view text) {
    rig.serialBridge.InjectText(text);
}

void Emulator::SetOutputCallback(std::function<void(char)> callback) {
    rig.acia.SetOutputCallback([this, cb = std::move(callback)](char c) {
        rig.serialBridge.ForwardOutputIfBridged(c, rig.esp8266);
        if (cb) {
            cb(c);
        }
    });
}

void Emulator::TriggerIRQ() {
    rig.interrupts.TriggerIRQ();
}

void Emulator::TriggerNMI() {
    rig.interrupts.TriggerNMI(rig.cpu);
}

void Emulator::Reset() {
    SetupHardware();
}

void Emulator::SetupHardware() {
    rig.lastAppliedSidIps = 0;
    SystemConfigurator::SetupHardware(rig, &engine, &savestateManager);
}

void Emulator::SetSIDEnabled(bool enabled) {
    if (rig.sidEnabledOverride && rig.sidEnabled == enabled) {
        return;
    }
    rig.sidEnabledOverride = true;
    rig.sidEnabled = enabled;
    SetupHardware();
}

int Emulator::StepBatch(int count) {
    if (count <= 0) {
        return 0;
    }
    static constexpr int MAX_BATCH_SIZE = 500000;
    static constexpr int NO_STOP = std::numeric_limits<int>::min();
    rig.EnsureWatchpointWriteHook();
    const bool hasBreakpoints = rig.breakpointManager.HasAnyBreakpointsFast();
    const bool hasComplex = rig.breakpointManager.HasComplexBreakpoints();
    const bool hooks = rig.bus.HasActiveHooks() ||
                       rig.logicAnalyzerEnabled.load(std::memory_order_relaxed);
    int remaining = count;
    int totalSteps = 0;
    while (remaining > 0 && !engine.IsHalted()) {
        const int chunk = std::min(remaining, MAX_BATCH_SIZE);
        int batchInstructions = 0;
        uint64_t batchCpuCycles = 0;
        uint64_t batchGpuCycles = 0;
        int stopCode = NO_STOP;
        const int steps = ExecutionKernel::ProcessBatch(
            rig, chunk, engine.GetTargetIPS(), hooks, hasBreakpoints, hasComplex,
            batchInstructions, batchCpuCycles, batchGpuCycles, stopCode);
        const uint64_t deltaCycles = batchCpuCycles + batchGpuCycles;
        if (deltaCycles > 0) {
            rig.totalCycles.fetch_add(deltaCycles, std::memory_order_relaxed);
        }
        if (batchInstructions > 0) {
            rig.totalInstructions.fetch_add(static_cast<uint64_t>(batchInstructions), std::memory_order_relaxed);
        }
        totalSteps += steps;
        remaining -= steps;
        if (stopCode != NO_STOP) {
            engine.HandleStop(stopCode);
            break;
        }
        if (steps < chunk) {
            break;
        }
    }
    PublishActiveGpuFrame();
    return totalSteps;
}

int Emulator::ProcessBatch(int count, bool hooks, bool hasBreakpoints, bool hasComplex, int& batchInstructions,
                           uint64_t& batchCpuCycles, uint64_t& batchGpuCycles, int& stopCode) {
    return ExecutionKernel::ProcessBatch(rig, count, engine.GetTargetIPS(), hooks, hasBreakpoints, hasComplex,
                                         batchInstructions, batchCpuCycles, batchGpuCycles, stopCode);
}

void Emulator::SaveInternalState(std::ostream& stateStream) {
    savestateManager.SaveInternalState(stateStream);
}

bool Emulator::LoadInternalState(std::istream& stateStream) {
    return savestateManager.LoadInternalState(stateStream);
}

}  // namespace Core
