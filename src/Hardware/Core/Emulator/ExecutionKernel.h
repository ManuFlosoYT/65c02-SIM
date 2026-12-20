#pragma once

#include <concepts>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/Emulator/LogicAnalyzerSampler.h"

namespace Core {

template <typename T>
concept GpuStepPolicy = requires(HardwareRig& rig, int& res, bool& cpuStepped, int count, int& i, uint64_t& gpuCycles) {
    { T::kBlocksCpu } -> std::convertible_to<bool>;
    { T::kTracksGpuCycles } -> std::convertible_to<bool>;
    { T::template RunTick<false, false>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTick<true, false>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTick<false, true>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::template RunTick<true, true>(rig, res, cpuStepped) } -> std::same_as<void>;
    { T::TrySkipDrawing(rig, count, i, gpuCycles) } -> std::convertible_to<bool>;
};

struct NoGpuPolicy {
    static constexpr bool kBlocksCpu = false;
    static constexpr bool kTracksGpuCycles = false;

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTick(HardwareRig& rig, int& res, bool& cpuStepped) {
        if constexpr (CycleAccurateMode) {
            res = rig.cpu.StepCycleAccurate<Debug>(rig.bus);
        } else {
            res = rig.cpu.StepFast<Debug>(rig.bus);
        }
        cpuStepped = true;
    }

    [[gnu::always_inline]] static inline bool TrySkipDrawing(HardwareRig&, int, int&, uint64_t&) noexcept {
        return false;
    }
};

struct StandardGpuPolicy {
    static constexpr bool kBlocksCpu = true;
    static constexpr bool kTracksGpuCycles = true;

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTick(HardwareRig& rig, int& res, bool& cpuStepped) {
        rig.gpu.GPU::Clock();
        if (rig.gpu.IsInBlankingInterval()) {
            if constexpr (CycleAccurateMode) {
                res = rig.cpu.StepCycleAccurate<Debug>(rig.bus);
            } else {
                res = rig.cpu.StepFast<Debug>(rig.bus);
            }
            cpuStepped = true;
        }
    }

    [[gnu::always_inline]] static inline bool TrySkipDrawing(HardwareRig& rig, int count, int& i,
                                                             uint64_t& localGpuCycles) {
        if (!rig.gpu.IsInBlankingInterval()) {
            const uint32_t waitCycles = rig.gpu.GetDrawingWaitCycles();
            if (waitCycles > 0 && (!rig.sidEnabled || rig.sid.IsDormant()) && rig.via.IsIdle() &&
                rig.acia.IsIdle() && rig.serialBridge.GetBaudDelay() == 0 &&
                !rig.interrupts.HasAnyPending() &&
                !rig.serialBridge.HasPendingInput(rig.esp8266)) [[likely]] {
                const auto rem = static_cast<uint32_t>(count - i);
                const uint32_t skip = (rem < waitCycles) ? rem : waitCycles;
                rig.gpu.SkipDrawingCycles(skip);
                rig.via.Clock(skip);
                if (rig.sidEnabled) {
                    rig.sid.Clock(skip);
                }
                localGpuCycles += skip;
                i += static_cast<int>(skip);
                return true;
            }
        }
        return false;
    }
};

struct MicroDosGpuPolicy {
    static constexpr bool kBlocksCpu = false;
    static constexpr bool kTracksGpuCycles = false;

    template <bool Debug, bool CycleAccurateMode>
    [[gnu::always_inline]] static inline void RunTick(HardwareRig& rig, int& res, bool& cpuStepped) {
        if constexpr (CycleAccurateMode) {
            res = rig.cpu.StepCycleAccurate<Debug>(rig.bus);
        } else {
            res = rig.cpu.StepFast<Debug>(rig.bus);
        }
        cpuStepped = true;
        rig.microDosGpu.Clock();
    }

    [[gnu::always_inline]] static inline bool TrySkipDrawing(HardwareRig&, int, int&, uint64_t&) noexcept {
        return false;
    }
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

[[gnu::always_inline]] inline void TickSingleCyclePeripherals(HardwareRig& rig, int ips) {
    rig.serialBridge.DecrementBaudDelay();
    rig.via.Clock();
    rig.acia.Clock(ips);
    if (rig.sidEnabled) {
        rig.sid.Clock();
    }
    rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
}

class ExecutionKernel {
   public:
    template <GpuStepPolicy Policy>
    [[gnu::always_inline]] static inline void SyncHardwareCycles(HardwareRig& rig, bool cpuStepped,
                                                                 bool isNewInstruction, int ips) {
        rig.lastStepCpuCycles = cpuStepped ? 1 : 0;
        if constexpr (Policy::kTracksGpuCycles) {
            rig.lastStepGpuCycles = cpuStepped ? 0 : 1;
        } else {
            rig.lastStepGpuCycles = 0;
        }
        TickSingleCyclePeripherals(rig, ips);

        if (cpuStepped && !rig.cpu.cycleAccurate && isNewInstruction) {
            const int extraCycles = rig.cpu.remainingCycles;
            if (extraCycles > 0) {
                const auto extra = static_cast<uint32_t>(extraCycles);
                rig.lastStepCpuCycles += extra;
                rig.serialBridge.DecrementBaudDelay(extraCycles);
                rig.via.Clock(extra);
                rig.acia.Clock(extra, ips);
                if (rig.sidEnabled) {
                    rig.sid.Clock(extra);
                }
                rig.interrupts.NotePeripheralIRQ(rig.via.isIRQAsserted() || rig.acia.HasIRQ());
            }
            rig.cpu.remainingCycles = 0;
        }
    }

    template <bool Debug, bool CycleAccurateMode, GpuStepPolicy Policy>
    static int StepInternal(HardwareRig& rig, int ips) {
        int res = 0;
        bool cpuStepped = false;
        bool isNewInstruction = true;
        if constexpr (Debug) {
            rig.bus.SetLastAccess(rig.cpu.PC, rig.bus.ReadDirect(rig.cpu.PC), true);
        }

        if constexpr (CycleAccurateMode) {
            isNewInstruction = (rig.cpu.remainingCycles == 0);
        }
        Policy::template RunTick<Debug, CycleAccurateMode>(rig, res, cpuStepped);
        SyncHardwareCycles<Policy>(rig, cpuStepped, isNewInstruction, ips);
        if (rig.serialBridge.HasPendingInput(rig.esp8266)) [[unlikely]] {
            rig.HandleSerialInput(ips);
        }

        if (cpuStepped && rig.interrupts.HasAnyPending()) [[unlikely]] {
            rig.interrupts.ServiceIfPending<Debug>(rig.cpu, rig.bus, rig.via, rig.acia);
        }

        if (rig.cpu.waiting && rig.cpu.remainingCycles == 0) [[unlikely]] {
            return 0;
        }

        if constexpr (Debug) {
            if (rig.logicAnalyzerEnabled.load(std::memory_order_relaxed)) [[unlikely]] {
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
                            bool hasComplex, int& batchInstructions, uint64_t& batchCpuCycles,
                            uint64_t& batchGpuCycles, int& stopCode);
};

}  // namespace Core
