#include "Hardware/Core/Emulator/ExecutionKernel.h"

#include <algorithm>
#include <limits>

namespace Core {

namespace {

template <bool CycleAccurateMode, GpuStepPolicy Policy>
int ProcessBatchImpl(HardwareRig& rig, int count, bool hooks, bool hasBreakpoints,
                     int& batchInstructions, uint64_t& batchCpuCycles, uint64_t& batchGpuCycles,
                     int& stopCode, int ips) {
    if constexpr (CycleAccurateMode) {
        if (!hooks && !hasBreakpoints) [[likely]] {
            const bool sidEnabled = rig.sidEnabled;
            rig.cpu.EnsureInit<false>(rig.bus);
            uint64_t localCpuCycles = 0;
            uint64_t localGpuCycles = 0;
            int localInstructions = 0;
            int i = 0;
            while (i < count) {
                if constexpr (Policy::kBlocksCpu) {
                    if (Policy::TrySkipDrawing(rig, count, i, localGpuCycles, ips, sidEnabled)) {
                        continue;
                    }
                }

                if (rig.cpu.remainingCycles > 0 && !rig.serialBridge.HasPendingInput(rig.esp8266)) {
                    const auto rem = static_cast<uint32_t>(count - i);
                    const auto cpuRem = static_cast<uint32_t>(rig.cpu.remainingCycles);
                    uint32_t skip = std::min(cpuRem, rem);
                    skip = std::min(skip, Policy::GetCpuSkipLimit(rig));
                    if (skip > 1U) {
                        rig.cpu.remainingCycles -= static_cast<int>(skip);
                        localCpuCycles += skip;
                        i += static_cast<int>(skip);
                        Policy::AdvanceSkippedCycles(rig, skip);
                        rig.serialBridge.DecrementBaudDelay(static_cast<int>(skip));
                        rig.via.Clock(skip);
                        rig.acia.Clock(skip, ips);
                        if (sidEnabled) {
                            rig.sid.Clock(skip);
                        }
                        rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
                        if ((rig.cpu.remainingCycles == 0 || rig.cpu.waiting) && rig.interrupts.HasAnyPending()) [[unlikely]] {
                            rig.interrupts.ServiceIfPendingUnchecked<false>(rig.cpu, rig.bus, rig.via, rig.acia);
                        }
                        continue;
                    }
                }

                if (rig.cpu.waiting && rig.cpu.remainingCycles == 0 &&
                    !rig.interrupts.HasAnyPending() &&
                    !rig.serialBridge.HasPendingInput(rig.esp8266)) [[unlikely]] {
                    const auto rem = static_cast<uint32_t>(count - i);
                    uint32_t skip = std::min(rem, Policy::GetCpuSkipLimit(rig));
                    skip = std::min(skip, rig.via.GetSafeSkipCycles());
                    skip = std::min(skip, rig.acia.GetSafeSkipCycles());
                    if (skip > 1U) {
                        localCpuCycles += skip;
                        localInstructions += static_cast<int>(skip);
                        i += static_cast<int>(skip);
                        Policy::AdvanceSkippedCycles(rig, skip);
                        rig.serialBridge.DecrementBaudDelay(static_cast<int>(skip));
                        rig.via.Clock(skip);
                        rig.acia.Clock(skip, ips);
                        if (sidEnabled) {
                            rig.sid.Clock(skip);
                        }
                        rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
                        continue;
                    }
                }

                const bool isNew = (rig.cpu.remainingCycles == 0);
                bool cpuStepped = false;
                int res = 0;
                Policy::template RunTickInitialized<false, true>(rig, res, cpuStepped);

                if (cpuStepped) {
                    localCpuCycles++;
                    if (isNew) {
                        localInstructions++;
                    }
                } else {
                    localGpuCycles++;
                }

                TickSingleCyclePeripherals(rig, ips, sidEnabled);
                if (rig.serialBridge.HasPendingInput(rig.esp8266)) [[unlikely]] {
                    rig.HandleSerialInput(ips);
                }
                if (cpuStepped && (rig.cpu.remainingCycles == 0 || rig.cpu.waiting) && rig.interrupts.HasAnyPending()) [[unlikely]] {
                    rig.interrupts.ServiceIfPendingUnchecked<false>(rig.cpu, rig.bus, rig.via, rig.acia);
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
                rig.cpu.EnsureInit(rig.bus);
                if (rig.breakpointManager.HasAlwaysComplexFast() ||
                    rig.breakpointManager.HasWatchpointTriggeredFast() ||
                    rig.breakpointManager.IsPCBreakpoint(rig.cpu.PC)) [[unlikely]] {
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
        const bool sidEnabled = rig.sidEnabled;
        rig.cpu.EnsureInit<false>(rig.bus);
        uint64_t localCpuCycles = 0;
        uint64_t localGpuCycles = 0;
        int localInstructions = 0;
        for (int i = 0; i < count; ++i) {
            bool cpuStepped = false;
            int res = 0;
            uint32_t lastCpu = 0U;
            Policy::template RunTickInitialized<false, false>(rig, res, cpuStepped);
            if (cpuStepped) {
                const uint32_t stepCycles = 1U + static_cast<uint32_t>(rig.cpu.remainingCycles);
                rig.cpu.remainingCycles = 0;
                lastCpu = stepCycles;
                localCpuCycles += stepCycles;
                localInstructions++;
                rig.serialBridge.DecrementBaudDelay(static_cast<int>(stepCycles));
                rig.via.Clock(stepCycles);
                rig.acia.Clock(stepCycles, ips);
                if (sidEnabled) {
                    rig.sid.Clock(stepCycles);
                }
                rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
            } else {
                localGpuCycles++;
                TickSingleCyclePeripherals(rig, ips, sidEnabled);
            }
            if (rig.serialBridge.HasPendingInput(rig.esp8266)) [[unlikely]] {
                rig.HandleSerialInput(ips);
            }
            if (cpuStepped && rig.interrupts.HasAnyPending()) [[unlikely]] {
                rig.interrupts.ServiceIfPendingUnchecked<false>(rig.cpu, rig.bus, rig.via, rig.acia);
            }
            if (res != 0) [[unlikely]] {
                batchInstructions += localInstructions;
                batchCpuCycles += localCpuCycles;
                batchGpuCycles += localGpuCycles;
                rig.lastStepCpuCycles = lastCpu;
                if constexpr (Policy::kTracksGpuCycles) {
                    rig.lastStepGpuCycles = cpuStepped ? 0 : 1;
                } else {
                    rig.lastStepGpuCycles = 0;
                }
                stopCode = res;
                return i + 1;
            }
        }
        batchInstructions += localInstructions;
        batchCpuCycles += localCpuCycles;
        batchGpuCycles += localGpuCycles;
        return count;
    }
    for (int i = 0; i < count; ++i) {
        if (hasBreakpoints) {
            rig.cpu.EnsureInit(rig.bus);
            if (rig.breakpointManager.HasAlwaysComplexFast() ||
                rig.breakpointManager.HasWatchpointTriggeredFast() ||
                rig.breakpointManager.IsPCBreakpoint(rig.cpu.PC)) [[unlikely]] {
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
    if (rig.sidEnabled && ips != rig.lastAppliedSidIps) [[unlikely]] {
        rig.sid.SetCpuClockRate(static_cast<double>(ips));
        rig.lastAppliedSidIps = ips;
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
    int ips = targetIps;
    if (ips <= 0) {
        ips = 1000000;
    }
    if (rig.sidEnabled && ips != rig.lastAppliedSidIps) [[unlikely]] {
        rig.sid.SetCpuClockRate(static_cast<double>(ips));
        rig.lastAppliedSidIps = ips;
    }

    Hardware::GPU* const curGpu = rig.activeGpu.load(std::memory_order_relaxed);
    const bool fastForward =
        rig.gpuEnabled && curGpu->BlocksCPU() && !rig.rasterBeamSlowMotion.load(std::memory_order_relaxed);
    const GpuMode mode = rig.GetActiveGpuMode();

    uint64_t deltaCycles = 0;
    uint64_t deltaInstructions = 0;
    const int res = DispatchExecutionMode(rig.cpu.cycleAccurate, mode, [&]<bool CycleAccurateMode, GpuStepPolicy Policy>() {
        auto stepOne = [&]() -> int {
            const bool isNewInstruction = !CycleAccurateMode || (rig.cpu.remainingCycles == 0);
            const int stepRes = hooks ? StepInternal<true, CycleAccurateMode, Policy>(rig, ips)
                                      : StepInternal<false, CycleAccurateMode, Policy>(rig, ips);
            deltaCycles += rig.lastStepCpuCycles + rig.lastStepGpuCycles;
            if (rig.lastStepCpuCycles > 0 && isNewInstruction) {
                deltaInstructions++;
            }
            return stepRes;
        };

        if (!fastForward) {
            return stepOne();
        }

        // Advance through the full drawing interval until the CPU executes one instruction
        static constexpr int MAX_GPU_STEP_CYCLES = Hardware::GPU::DISPLAY_WIDTH * Hardware::GPU::DISPLAY_HEIGHT;
        int loopRes = 0;
        bool cpuRan = false;
        for (int i = 0; i < MAX_GPU_STEP_CYCLES && !cpuRan; ++i) {
            cpuRan = curGpu->IsInBlankingInterval();
            loopRes = stepOne();
            if (loopRes != 0) {
                break;
            }
        }
        return loopRes;
    });

    if (deltaCycles > 0) {
        rig.totalCycles.fetch_add(deltaCycles, std::memory_order_relaxed);
    }
    if (deltaInstructions > 0) {
        rig.totalInstructions.fetch_add(deltaInstructions, std::memory_order_relaxed);
    }
    return res;
}

int ExecutionKernel::ProcessBatch(HardwareRig& rig, int count, int targetIps, bool hooks, bool hasBreakpoints,
                                  bool /*hasComplex*/, int& batchInstructions, uint64_t& batchCpuCycles,
                                  uint64_t& batchGpuCycles, int& stopCode) {
    stopCode = std::numeric_limits<int>::min();
    int ips = targetIps;
    if (ips <= 0) {
        ips = 1000000;
    }
    if (rig.sidEnabled && ips != rig.lastAppliedSidIps) [[unlikely]] {
        rig.sid.SetCpuClockRate(static_cast<double>(ips));
        rig.lastAppliedSidIps = ips;
    }

    const GpuMode mode = rig.GetActiveGpuMode();
    return DispatchExecutionMode(rig.cpu.cycleAccurate, mode, [&]<bool CycleAccurateMode, GpuStepPolicy Policy>() {
        return ProcessBatchImpl<CycleAccurateMode, Policy>(
            rig, count, hooks, hasBreakpoints, batchInstructions, batchCpuCycles, batchGpuCycles, stopCode,
            ips);
    });
}

}  // namespace Core
