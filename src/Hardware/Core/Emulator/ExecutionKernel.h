#pragma once

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/Emulator/LogicAnalyzerSampler.h"
#include "Hardware/Core/HardwareConstants.h"

namespace Core {

template <bool Debug, bool CycleAccurateMode, bool Initialized>
[[gnu::always_inline]] inline void StepCpu(HardwareRig& rig, int& res, bool& cpuStepped) {
    if constexpr (Initialized) {
        if constexpr (CycleAccurateMode) {
            res = rig.cpu.StepCycleAccurateInitialized<Debug>(rig.bus);
        } else {
            res = rig.cpu.StepFastInitialized<Debug>(rig.bus);
        }
    } else {
        if constexpr (CycleAccurateMode) {
            res = rig.cpu.StepCycleAccurate<Debug>(rig.bus);
        } else {
            res = rig.cpu.StepFast<Debug>(rig.bus);
        }
    }
    cpuStepped = true;
}

[[gnu::always_inline]] inline void TickPeripherals(HardwareRig& rig, uint32_t cycles, int ips, bool sidEnabled) {
    rig.serialBridge.DecrementBaudDelay(static_cast<int>(cycles));
    rig.via.Clock(cycles);
    rig.acia.Clock(cycles, ips);
    if (sidEnabled) {
        rig.sid.Clock(cycles);
    }
    rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
}

[[gnu::always_inline]] inline void TickSingleCyclePeripherals(HardwareRig& rig, int ips, bool sidEnabled) {
    rig.serialBridge.DecrementBaudDelay();
    rig.via.Clock();
    rig.acia.Clock(ips);
    if (sidEnabled) {
        rig.sid.Clock();
    }
    rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
}

template <typename T>
concept GpuStepPolicy = requires(HardwareRig& rig, const HardwareRig& crig, int& res, bool& cpuStepped, int count,
                                 int& i, uint64_t& gpuCycles, int ips, bool sidEnabled, uint32_t skip) {
    { T::kBlocksCpu } -> std::convertible_to<bool>;
    { T::kTracksGpuCycles } -> std::convertible_to<bool>;
    { T::template RunTick<false, false>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTick<true, false>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTick<false, true>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTick<true, true>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTickInitialized<false, false>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTickInitialized<false, true>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::TrySkipDrawing(rig, count, i, gpuCycles, ips, sidEnabled) } -> std::convertible_to<bool>;
    { T::GetCpuSkipLimit(crig) } -> std::convertible_to<uint32_t>;
    { T::AdvanceSkippedCycles(rig, skip) } -> std::same_as<void>;
};

struct NoGpuPolicy {
    static constexpr bool kBlocksCpu = false;
    static constexpr bool kTracksGpuCycles = false;

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTick(HardwareRig& rig, int& res, bool& cpuStepped) {
        StepCpu<Debug, CycleAccurateMode, false>(rig, res, cpuStepped);
    }

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTickInitialized(HardwareRig& rig, int& res, bool& cpuStepped) {
        StepCpu<Debug, CycleAccurateMode, true>(rig, res, cpuStepped);
    }

    [[gnu::always_inline]] static inline bool TrySkipDrawing(HardwareRig&, int, int&, uint64_t&, int, bool) noexcept {
        return false;
    }

    [[gnu::always_inline]] static inline uint32_t GetCpuSkipLimit(const HardwareRig&) noexcept {
        return UINT32_MAX;
    }

    [[gnu::always_inline]] static inline void AdvanceSkippedCycles(HardwareRig&, uint32_t) noexcept {}
};

struct StandardGpuPolicy {
    static constexpr bool kBlocksCpu = true;
    static constexpr bool kTracksGpuCycles = true;

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTick(HardwareRig& rig, int& res, bool& cpuStepped) {
        rig.gpu.GPU::Clock();
        if (rig.gpu.IsInBlankingInterval()) {
            StepCpu<Debug, CycleAccurateMode, false>(rig, res, cpuStepped);
        }
    }

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTickInitialized(HardwareRig& rig, int& res, bool& cpuStepped) {
        rig.gpu.GPU::Clock();
        if (rig.gpu.IsInBlankingInterval()) {
            StepCpu<Debug, CycleAccurateMode, true>(rig, res, cpuStepped);
        }
    }

    [[gnu::always_inline]] static inline bool TrySkipDrawing(HardwareRig& rig, int count, int& i,
                                                             uint64_t& localGpuCycles, int ips, bool sidEnabled) {
        if (!rig.gpu.IsInBlankingInterval()) {
            const uint32_t waitCycles = rig.gpu.GetDrawingWaitCycles();
            if (waitCycles > 0 && !rig.interrupts.HasAnyPending() &&
                !rig.serialBridge.HasPendingInput(rig.esp8266)) [[likely]] {
                const auto rem = static_cast<uint32_t>(count - i);
                uint32_t skip = std::min(rem, waitCycles);
                skip = std::min(skip, rig.via.GetSafeSkipCycles());
                skip = std::min(skip, rig.acia.GetSafeSkipCycles());
                if (skip > 0U) [[likely]] {
                    rig.gpu.SkipDrawingCycles(skip);
                    TickPeripherals(rig, skip, ips, sidEnabled);
                    localGpuCycles += skip;
                    i += static_cast<int>(skip);
                    return true;
                }
            }
        }
        return false;
    }

    [[gnu::always_inline]] static inline uint32_t GetCpuSkipLimit(const HardwareRig& rig) noexcept {
        const auto& rt = rig.gpu.GetRasterTiming();
        return (rt.IsInBlankingInterval() && rt.ticksToNextEvent > 1U)
                   ? static_cast<uint32_t>(rt.ticksToNextEvent - 1U)
                   : 0U;
    }

    [[gnu::always_inline]] static inline void AdvanceSkippedCycles(HardwareRig& rig, uint32_t skip) noexcept {
        rig.gpu.SkipDrawingCycles(skip);
    }
};

struct MicroDosGpuPolicy {
    static constexpr bool kBlocksCpu = false;
    static constexpr bool kTracksGpuCycles = false;

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTick(HardwareRig& rig, int& res, bool& cpuStepped) {
        StepCpu<Debug, CycleAccurateMode, false>(rig, res, cpuStepped);
        rig.microDosGpu.Clock();
    }

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTickInitialized(HardwareRig& rig, int& res, bool& cpuStepped) {
        StepCpu<Debug, CycleAccurateMode, true>(rig, res, cpuStepped);
        rig.microDosGpu.Clock();
    }

    [[gnu::always_inline]] static inline bool TrySkipDrawing(HardwareRig&, int, int&, uint64_t&, int, bool) noexcept {
        return false;
    }

    // MicroDosGPU does not expose mouseArbiter.NeedsClock(bool) publicly yet
    [[gnu::always_inline]] static inline uint32_t GetCpuSkipLimit(const HardwareRig&) noexcept {
        return 0U;
    }

    [[gnu::always_inline]] static inline void AdvanceSkippedCycles(HardwareRig&, uint32_t) noexcept {}
};

static_assert(GpuStepPolicy<NoGpuPolicy>);
static_assert(GpuStepPolicy<StandardGpuPolicy>);
static_assert(GpuStepPolicy<MicroDosGpuPolicy>);
static_assert(std::is_empty_v<NoGpuPolicy>);
static_assert(std::is_empty_v<StandardGpuPolicy>);
static_assert(std::is_empty_v<MicroDosGpuPolicy>);

template <typename Fn>
[[gnu::always_inline]] inline decltype(auto) DispatchExecutionMode(bool cycleAccurate, GpuMode mode, Fn&& fn) {
    if (cycleAccurate) {
        switch (mode) {
            case GpuMode::None:
                return std::forward<Fn>(fn).template operator()<true, NoGpuPolicy>();
            case GpuMode::Standard:
                return std::forward<Fn>(fn).template operator()<true, StandardGpuPolicy>();
            case GpuMode::MicroDos:
                return std::forward<Fn>(fn).template operator()<true, MicroDosGpuPolicy>();
        }
        std::unreachable();
    }
    switch (mode) {
        case GpuMode::None:
            return std::forward<Fn>(fn).template operator()<false, NoGpuPolicy>();
        case GpuMode::Standard:
            return std::forward<Fn>(fn).template operator()<false, StandardGpuPolicy>();
        case GpuMode::MicroDos:
            return std::forward<Fn>(fn).template operator()<false, MicroDosGpuPolicy>();
    }
    std::unreachable();
}

class ExecutionKernel {
   public:
    template <bool CycleAccurateMode, GpuStepPolicy Policy>
    [[gnu::always_inline]] static inline void SyncHardwareCycles(HardwareRig& rig, bool cpuStepped,
                                                                 bool isNewInstruction, int ips, bool sidEnabled) {
        if constexpr (CycleAccurateMode) {
            rig.lastStepCpuCycles = cpuStepped ? 1 : 0;
            if constexpr (Policy::kTracksGpuCycles) {
                rig.lastStepGpuCycles = cpuStepped ? 0 : 1;
            } else {
                rig.lastStepGpuCycles = 0;
            }
            TickSingleCyclePeripherals(rig, ips, sidEnabled);
        } else if (cpuStepped && isNewInstruction) {
            const uint32_t stepCycles = 1U + static_cast<uint32_t>(rig.cpu.remainingCycles);
            rig.cpu.remainingCycles = 0;
            rig.lastStepCpuCycles = stepCycles;
            rig.lastStepGpuCycles = 0;
            TickPeripherals(rig, stepCycles, ips, sidEnabled);
        } else {
            rig.lastStepCpuCycles = 0;
            if constexpr (Policy::kTracksGpuCycles) {
                rig.lastStepGpuCycles = cpuStepped ? 0 : 1;
            } else {
                rig.lastStepGpuCycles = 0;
            }
            TickSingleCyclePeripherals(rig, ips, sidEnabled);
        }
    }

    template <bool Debug, bool CycleAccurateMode, GpuStepPolicy Policy>
    static int StepInternal(HardwareRig& rig, int ips) {
        int res = 0;
        bool cpuStepped = false;
        bool isNewInstruction = true;
        [[maybe_unused]] bool laEnabled = false;
        if constexpr (Debug) {
            laEnabled = rig.logicAnalyzerEnabled.load(std::memory_order_relaxed);
            if (laEnabled) [[unlikely]] {
                rig.bus.SetLastAccess(rig.cpu.PC, rig.bus.ReadDirect(rig.cpu.PC), true);
            }
        }

        if constexpr (CycleAccurateMode) {
            isNewInstruction = (rig.cpu.remainingCycles == 0);
        }
        Policy::template RunTick<Debug, CycleAccurateMode>(rig, res, cpuStepped);
        SyncHardwareCycles<CycleAccurateMode, Policy>(rig, cpuStepped, isNewInstruction, ips, rig.sidEnabled);
        if (rig.serialBridge.HasPendingInput(rig.esp8266)) [[unlikely]] {
            rig.HandleSerialInput(ips);
        }

        if (cpuStepped && (rig.cpu.remainingCycles == 0 || rig.cpu.waiting) && rig.interrupts.HasAnyPending()) [[unlikely]] {
            rig.interrupts.ServiceIfPendingUnchecked<Debug>(rig.cpu, rig.bus, rig.via, rig.acia);
        }

        if constexpr (Debug) {
            if (rig.cpu.waiting && rig.cpu.remainingCycles == 0) [[unlikely]] {
                return 0;
            }
            if (laEnabled) [[unlikely]] {
                LogicAnalyzerSampler::Sample(rig, rig.bus.GetLastAddress(), rig.bus.GetLastData(),
                                             rig.bus.GetLastRw(), isNewInstruction);
            }
        }

        return res;
    }

    template <bool Debug>
    static int StepOnce(HardwareRig& rig, int targetIps);

    static int StepInteractive(HardwareRig& rig, int targetIps, bool hooks);

    static int ProcessBatch(HardwareRig& rig, int count, int targetIps, bool hooks, bool hasBreakpoints,
                            int& batchInstructions, uint64_t& batchCpuCycles, uint64_t& batchGpuCycles,
                            int& stopCode);

    template <typename ContinueFn, typename OnChunkFn, typename OnStopFn>
    [[gnu::always_inline]] static inline int RunBatchChunks(HardwareRig& rig, int count, int targetIps,
                                                            ContinueFn&& shouldContinue, OnChunkFn&& onChunk,
                                                            OnStopFn&& onStop) {
        if (count <= 0) {
            return 0;
        }
        rig.EnsureWatchpointWriteHook();
        const bool hasBreakpoints = rig.breakpointManager.HasAnyBreakpointsFast();
        const bool hooks = rig.bus.HasActiveHooks() ||
                           rig.logicAnalyzerEnabled.load(std::memory_order_relaxed);
        int remaining = count;
        int totalSteps = 0;
        while (remaining > 0 && shouldContinue()) {
            const int chunk = std::min(remaining, Hardware::kMaxExecutionBatchSize);
            int batchInstructions = 0;
            uint64_t batchCpuCycles = 0;
            uint64_t batchGpuCycles = 0;
            int stopCode = Hardware::kNoStopCode;
            const int steps = onChunk(rig, chunk, targetIps, hooks, hasBreakpoints, batchInstructions,
                                      batchCpuCycles, batchGpuCycles, stopCode);
            totalSteps += steps;
            remaining -= steps;
            if (stopCode != Hardware::kNoStopCode) {
                onStop(stopCode);
                break;
            }
            if (steps < chunk) {
                break;
            }
        }
        return totalSteps;
    }
};

}  // namespace Core
