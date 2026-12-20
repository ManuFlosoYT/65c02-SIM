#include "Hardware/Core/Emulator/ExecutionKernel.h"

#include <limits>

namespace Core {

namespace {

template <bool CycleAccurateMode, GpuStepPolicy Policy>
int ProcessBatchImpl(HardwareRig& rig, int count, bool hooks, bool hasBreakpoints, bool hasComplex,
                     int& batchInstructions, uint64_t& batchCpuCycles, uint64_t& batchGpuCycles,
                     int& stopCode, int ips) {
    if constexpr (CycleAccurateMode) {
        if (!hooks && !hasBreakpoints) [[likely]] {
            uint64_t localCpuCycles = 0;
            uint64_t localGpuCycles = 0;
            int localInstructions = 0;
            int i = 0;
            while (i < count) {
                if constexpr (Policy::kBlocksCpu) {
                    if (Policy::TrySkipDrawing(rig, count, i, localGpuCycles)) {
                        continue;
                    }
                }

                const bool isNew = (rig.cpu.remainingCycles == 0);
                bool cpuStepped = false;
                int res = 0;
                Policy::template RunTick<false, true>(rig, res, cpuStepped);

                if (cpuStepped) {
                    localCpuCycles++;
                    if (isNew) {
                        localInstructions++;
                    }
                } else {
                    localGpuCycles++;
                }

                TickSingleCyclePeripherals(rig, ips);
                if (rig.serialBridge.HasPendingInput(rig.esp8266)) [[unlikely]] {
                    rig.HandleSerialInput(ips);
                }
                if (cpuStepped && rig.interrupts.HasAnyPending()) [[unlikely]] {
                    rig.interrupts.ServiceIfPending<false>(rig.cpu, rig.bus, rig.via, rig.acia);
                }

                ++i;
                if (res != 0) [[unlikely]] {
                    batchInstructions += localInstructions;
                    batchCpuCycles += localCpuCycles;
                    batchGpuCycles += localGpuCycles;
                    rig.lastStepCpuCycles = cpuStepped ? 1 : 0;
                    if constexpr (Policy::kTracksGpuCycles) {
                        rig.lastStepGpuCycles = cpuStepped ? 0 : 1;
                    } else {
                        rig.lastStepGpuCycles = 0;
                    }
                    stopCode = res;
                    return i;
                }
            }
            batchInstructions += localInstructions;
            batchCpuCycles += localCpuCycles;
            batchGpuCycles += localGpuCycles;
            return count;
        }
        for (int i = 0; i < count; ++i) {
            const bool isNew = (rig.cpu.remainingCycles == 0);
            if (hasBreakpoints && isNew) {
                if (!rig.cpu.isInit) {
                    rig.cpu.EnsureInit(rig.bus);
                }
                if (hasComplex || rig.breakpointManager.IsPCBreakpoint(rig.cpu.PC)) [[unlikely]] {
                    if (rig.breakpointManager.Evaluate(rig.cpu, rig.bus) > 0) {
                        stopCode = 0;
                        return i;
                    }
                }
            }
            const int res = hooks ? ExecutionKernel::StepInternal<true, true, Policy>(rig, ips)
                                  : ExecutionKernel::StepInternal<false, true, Policy>(rig, ips);

            if (isNew && rig.lastStepCpuCycles > 0) {
                batchInstructions++;
            }
            batchCpuCycles += rig.lastStepCpuCycles;
            batchGpuCycles += rig.lastStepGpuCycles;

            if (res != 0) [[unlikely]] {
                stopCode = res;
                return i + 1;
            }
        }
        return count;
    }

    if (!hooks && !hasBreakpoints) [[likely]] {
        for (int i = 0; i < count; ++i) {
            const int res = ExecutionKernel::StepInternal<false, false, Policy>(rig, ips);
            if (rig.lastStepCpuCycles > 0) {
                batchInstructions++;
            }
            batchCpuCycles += rig.lastStepCpuCycles;
            batchGpuCycles += rig.lastStepGpuCycles;
            if (res != 0) [[unlikely]] {
                stopCode = res;
                return i + 1;
            }
        }
        return count;
    }
    for (int i = 0; i < count; ++i) {
        if (hasBreakpoints) {
            if (!rig.cpu.isInit) {
                rig.cpu.EnsureInit(rig.bus);
            }
            if (hasComplex || rig.breakpointManager.IsPCBreakpoint(rig.cpu.PC)) [[unlikely]] {
                if (rig.breakpointManager.Evaluate(rig.cpu, rig.bus) > 0) {
                    stopCode = 0;
                    return i;
                }
            }
        }
        const int res = hooks ? ExecutionKernel::StepInternal<true, false, Policy>(rig, ips)
                              : ExecutionKernel::StepInternal<false, false, Policy>(rig, ips);

        if (rig.lastStepCpuCycles > 0) {
            batchInstructions++;
        }
        batchCpuCycles += rig.lastStepCpuCycles;
        batchGpuCycles += rig.lastStepGpuCycles;

        if (res != 0) [[unlikely]] {
            stopCode = res;
            return i + 1;
        }
    }
    return count;
}

}  // namespace

template <bool Debug>
int ExecutionKernel::StepOnce(HardwareRig& rig, int targetIps) {
    int ips = targetIps;
    if (ips <= 0) {
        ips = 1000000;
    }
    if (rig.sidEnabled) {
        rig.sid.SetCpuClockRate(static_cast<double>(ips));
    }
    const bool isNewInstruction = !rig.cpu.cycleAccurate || (rig.cpu.remainingCycles == 0);
    const GpuMode mode = rig.GetActiveGpuMode();
    const int res = DispatchExecutionMode(rig.cpu.cycleAccurate, mode, [&]<bool CycleAccurateMode, GpuStepPolicy Policy>() {
        return StepInternal<Debug, CycleAccurateMode, Policy>(rig, ips);
    });
    rig.totalCycles.fetch_add(rig.lastStepCpuCycles + rig.lastStepGpuCycles, std::memory_order_relaxed);
    if (rig.lastStepCpuCycles > 0 && isNewInstruction) {
        rig.totalInstructions.fetch_add(1, std::memory_order_relaxed);
    }
    return res;
}

template int ExecutionKernel::StepOnce<true>(HardwareRig& rig, int targetIps);
template int ExecutionKernel::StepOnce<false>(HardwareRig& rig, int targetIps);

int ExecutionKernel::StepInteractive(HardwareRig& rig, int targetIps, bool hooks) {
    Hardware::GPU* const curGpu = rig.activeGpu.load(std::memory_order_relaxed);
    if (!rig.gpuEnabled || !curGpu->BlocksCPU() || rig.rasterBeamSlowMotion.load(std::memory_order_relaxed)) {
        return hooks ? StepOnce<true>(rig, targetIps) : StepOnce<false>(rig, targetIps);
    }

    // Advance through the full drawing interval until the CPU executes one instruction
    static constexpr int MAX_GPU_STEP_CYCLES = Hardware::GPU::DISPLAY_WIDTH * Hardware::GPU::DISPLAY_HEIGHT;
    int res = 0;
    bool cpuRan = false;
    for (int i = 0; i < MAX_GPU_STEP_CYCLES && !cpuRan; ++i) {
        cpuRan = curGpu->IsInBlankingInterval();
        res = hooks ? StepOnce<true>(rig, targetIps) : StepOnce<false>(rig, targetIps);
        if (res != 0) {
            break;
        }
    }
    return res;
}

int ExecutionKernel::ProcessBatch(HardwareRig& rig, int count, int targetIps, bool hooks, bool hasBreakpoints,
                                  bool hasComplex, int& batchInstructions, uint64_t& batchCpuCycles,
                                  uint64_t& batchGpuCycles, int& stopCode) {
    stopCode = std::numeric_limits<int>::min();
    int ips = targetIps;
    if (ips <= 0) {
        ips = 1000000;
    }
    if (rig.sidEnabled) {
        rig.sid.SetCpuClockRate(static_cast<double>(ips));
    }

    const GpuMode mode = rig.GetActiveGpuMode();
    return DispatchExecutionMode(rig.cpu.cycleAccurate, mode, [&]<bool CycleAccurateMode, GpuStepPolicy Policy>() {
        return ProcessBatchImpl<CycleAccurateMode, Policy>(
            rig, count, hooks, hasBreakpoints, hasComplex, batchInstructions, batchCpuCycles, batchGpuCycles, stopCode,
            ips);
    });
}

}  // namespace Core
