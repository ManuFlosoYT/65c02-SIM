#include "Hardware/Core/Emulator/EmulationEngine.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <thread>
#include <utility>

#include "Hardware/Core/CartridgeLoader.h"
#include "Hardware/Core/Emulator/ExecutionKernel.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/Logger.h"
#include "Scripting/ScriptEngine.h"

namespace Core {

EmulationEngine::EmulationEngine(HardwareRig& rig,
                                 Hardware::ScriptEngine& scriptEngine,
                                 std::function<void()> onSliceStep,
                                 std::function<void(std::string_view)> onError,
                                 std::function<void(const std::string&)> onAutoReload)
    : rig(rig),
      scriptEngine(scriptEngine),
      onSliceStep(std::move(onSliceStep)),
      onError(std::move(onError)),
      onAutoReload(std::move(onAutoReload)) {}

EmulationEngine::~EmulationEngine() {
    Stop();
}

void EmulationEngine::Start() {
    if (running) {
        return;
    }
    running = true;
    paused = true;
    emulatorThread = std::thread(&EmulationEngine::ThreadLoop, this);
}

void EmulationEngine::Stop() {
    scriptEngine.Stop();
    {
        std::lock_guard<std::mutex> lock(threadMutex);
        running = false;
        paused = false;
        pauseCV.notify_all();
    }
    rig.sid.StopRecording();
    if (rig.cartridge.loaded && !rig.cartridge.sdCardPath.empty()) {
        Core::CartridgeLoader::SaveSDToZip(rig.cartridge);
    }
    if (emulatorThread.joinable()) {
        emulatorThread.join();
    }
}

void EmulationEngine::Pause() {
    {
        std::lock_guard<std::mutex> lock(threadMutex);
        if (paused.exchange(true)) {
            return;
        }
        pauseCV.notify_all();
    }
    rig.sid.SetEmulationPaused(true);
}

void EmulationEngine::Resume() {
    totalCyclesAtLastResume = rig.totalCycles;
    rig.sid.SetEmulationPaused(false);
    {
        std::lock_guard<std::mutex> lock(threadMutex);
        paused = false;
        pauseCV.notify_all();
    }
}

void EmulationEngine::WaitUntilSafeToMutate() {
    if (!running || std::this_thread::get_id() == emulatorThread.get_id()) {
        paused = true;
        isActuallyPaused = true;
        return;
    }
    if (!paused) {
        Pause();
    }
    while (!isActuallyPaused.load(std::memory_order_acquire)) {
        if (!running) {
            return;
        }
        std::this_thread::yield();
    }
}

void EmulationEngine::ThreadLoop() {
    using namespace std::chrono;
    auto nextSliceTime = high_resolution_clock::now();
    uint64_t cyclesThisSecond = 0;
    uint64_t cpuCyclesThisSecond = 0;
    uint64_t gpuCyclesThisSecond = 0;
    uint64_t instructionsThisSecond = 0;
    uint64_t slicesThisSecond = 0;
    uint64_t emulationThisSecond = 0;
    uint64_t sleepThisSecond = 0;
    uint64_t lateThisSecond = 0;
    auto lastSecondTime = high_resolution_clock::now();

    double instructionAccumulator = 0.0;
    auto lastWatchCheck = high_resolution_clock::now();

    try {
        while (running.load(std::memory_order_relaxed)) {
            if (paused.load(std::memory_order_relaxed)) {
                isActuallyPaused.store(true, std::memory_order_release);
                std::unique_lock<std::mutex> lock(threadMutex);
                pauseCV.wait(lock, [this] { return !paused || !running; });
                isActuallyPaused.store(false, std::memory_order_release);
                nextSliceTime = high_resolution_clock::now();
                lastSecondTime = nextSliceTime;
            }
            if (!running.load(std::memory_order_relaxed)) {
                break;
            }

            if (scriptEngine.HasPendingScript()) {
                scriptEngine.ExecutePendingScript();
                continue;
            }

            int currentTarget = targetIPS.load(std::memory_order_relaxed);
            if (currentTarget <= 0) {
                currentTarget = 1;
            }

            constexpr int sliceDurationMs = 10;
            const double targetPerSlice = static_cast<double>(currentTarget) / (1000.0 / sliceDurationMs);

            instructionAccumulator += targetPerSlice;
            const int instructionsPerSlice = static_cast<int>(instructionAccumulator);
            instructionAccumulator -= instructionsPerSlice;

            isActuallyPaused.store(false, std::memory_order_release);
            const auto sliceStart = high_resolution_clock::now();
            const SliceResult slice = EmulateSlice(instructionsPerSlice);
            const auto sliceEnd = high_resolution_clock::now();
            emulationThisSecond += static_cast<uint64_t>(duration_cast<nanoseconds>(sliceEnd - sliceStart).count());
            cyclesThisSecond += slice.cycles;
            cpuCyclesThisSecond += slice.cpuCycles;
            gpuCyclesThisSecond += slice.gpuCycles;
            instructionsThisSecond += slice.instructions;
            slicesThisSecond++;

            if (duration_cast<seconds>(sliceEnd - lastSecondTime).count() >= 1) {
                telemetry.CommitSecond(cyclesThisSecond, cpuCyclesThisSecond, gpuCyclesThisSecond,
                                       instructionsThisSecond, slicesThisSecond, emulationThisSecond,
                                       sleepThisSecond, lateThisSecond);
                cyclesThisSecond = 0;
                cpuCyclesThisSecond = 0;
                gpuCyclesThisSecond = 0;
                instructionsThisSecond = 0;
                slicesThisSecond = 0;
                emulationThisSecond = 0;
                sleepThisSecond = 0;
                lateThisSecond = 0;
                lastSecondTime = sliceEnd;
            }

            nextSliceTime += milliseconds(sliceDurationMs);

            if (sliceEnd < nextSliceTime) {
                sleepThisSecond += static_cast<uint64_t>(duration_cast<nanoseconds>(nextSliceTime - sliceEnd).count());
                std::this_thread::sleep_until(nextSliceTime);
            } else {
                lateThisSecond += static_cast<uint64_t>(duration_cast<nanoseconds>(sliceEnd - nextSliceTime).count());
                nextSliceTime = sliceEnd;
                std::this_thread::yield();
            }

            CheckAutoReload(lastWatchCheck, sliceEnd);
        }
    } catch (const std::exception& e) {
        if (onError) {
            onError(e.what());
        }
        running.store(false, std::memory_order_release);
    } catch (...) {
        if (onError) {
            onError("Fatal unhandled exception in emulation thread");
        }
        running.store(false, std::memory_order_release);
    }
}

EmulationEngine::SliceResult EmulationEngine::EmulateSlice(int instructionsPerSlice) {
    using namespace std::chrono;
    if (instructionsPerSlice <= 0) {
        return {};
    }

    uint64_t localCpuCycleDelta = 0;
    uint64_t localGpuCycleDelta = 0;
    uint64_t localInstructionDelta = 0;
    bool totalsCommitted = false;

    if (onSliceStep) {
        onSliceStep();
    }

    ExecutionKernel::RunBatchChunks(
        rig, instructionsPerSlice, GetTargetIPS(), []() noexcept { return true; },
        [&](HardwareRig& r, int chunk, int targetIps, bool hooks, bool hasBreakpoints, int& batchInstructions,
            uint64_t& batchCpuCycles, uint64_t& batchGpuCycles, int& stopCode) {
            const auto batchStart = high_resolution_clock::now();
            const int stepsInBatch = ExecutionKernel::ProcessBatch(
                r, chunk, targetIps, hooks, hasBreakpoints,
                batchInstructions, batchCpuCycles, batchGpuCycles, stopCode);
            const auto batchEnd = high_resolution_clock::now();
            const auto batchNs = static_cast<uint64_t>(duration_cast<nanoseconds>(batchEnd - batchStart).count());
            telemetry.RecordBatch(batchNs, batchCpuCycles + batchGpuCycles);
            localCpuCycleDelta += batchCpuCycles;
            localGpuCycleDelta += batchGpuCycles;
            localInstructionDelta += static_cast<uint64_t>(batchInstructions);
            return stepsInBatch;
        },
        [&](int stopCode) {
            rig.totalCycles.fetch_add(localCpuCycleDelta + localGpuCycleDelta, std::memory_order_relaxed);
            rig.totalInstructions.fetch_add(localInstructionDelta, std::memory_order_relaxed);
            totalsCommitted = true;
            HandleStop(stopCode);
        });

    if (!totalsCommitted && (localCpuCycleDelta + localGpuCycleDelta) > 0) {
        rig.totalCycles.fetch_add(localCpuCycleDelta + localGpuCycleDelta, std::memory_order_relaxed);
    }
    if (!totalsCommitted && localInstructionDelta > 0) {
        rig.totalInstructions.fetch_add(localInstructionDelta, std::memory_order_relaxed);
    }

    rig.PublishActiveGpuFrame();

    return {
        .cycles = localCpuCycleDelta + localGpuCycleDelta,
        .cpuCycles = localCpuCycleDelta,
        .gpuCycles = localGpuCycleDelta,
        .instructions = localInstructionDelta,
    };
}

void EmulationEngine::HandleStop(int code) {
    Pause();
    if (rig.totalCycles > totalCyclesAtLastResume) {
        rig.sid.StopRecording();
    }
    halted = true;
    if (code != 0) {
        Core::Logger::Error("Emulator stopped with code: {}", code);
    }
    rig.sid.SetEmulationPaused(true);
    rig.PublishActiveGpuFrame();
}

void EmulationEngine::CheckAutoReload(std::chrono::high_resolution_clock::time_point& lastWatchCheck,
                                      std::chrono::high_resolution_clock::time_point now) {
    if (fileWatcher.PollModified(rig.currentBinPath, lastWatchCheck, now)) {
        if (onAutoReload) {
            onAutoReload(rig.currentBinPath);
        }
    }
}

}  // namespace Core
