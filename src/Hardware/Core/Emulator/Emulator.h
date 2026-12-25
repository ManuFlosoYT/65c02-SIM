#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>

#include "Backend/IEmulatorBackend.h"
#include "Hardware/Core/Emulator/EmulationEngine.h"
#include "Hardware/Core/Emulator/HardwareRig.h"
#include "Hardware/Core/Emulator/LogicAnalyzerSampler.h"
#include "Hardware/Core/Emulator/SavestateManager.h"
#include "Scripting/ScriptEngine.h"

namespace Core {

using namespace Hardware;

class Emulator final : public Backend::IEmulatorBackend {
   public:
    using RuntimeStats = EmulationEngine::RuntimeStats;

    Emulator();
    ~Emulator() override { Stop(); }

    Emulator(const Emulator&) = delete;
    Emulator& operator=(const Emulator&) = delete;
    Emulator(Emulator&&) = delete;
    Emulator& operator=(Emulator&&) = delete;

    [[nodiscard]] bool HasError() const noexcept override { return hasError; }
    [[nodiscard]] const std::string& GetLastError() const noexcept override { return lastError; }
    void SetError(std::string_view msg) override {
        hasError = true;
        lastError = std::string(msg);
    }
    void ClearError() noexcept override {
        hasError = false;
        lastError.clear();
    }

    bool Init(const std::string& binPath, std::string& errorMsg) override;
    bool InitFromMemory(std::span<const uint8_t> data, const std::string& name, std::string& errorMsg) override;
    void Reset() override;

    bool SaveState(const std::string& filename) override;
    bool LoadState(const std::string& filename, bool forceLoad = false) override;

    void Rewind() override;
    [[nodiscard]] bool CanRewind() const override;
    void StepBack() override;

    int Step() override;
    int StepBatch(int count) override;
    template <bool Debug>
    int Step();

    void TriggerIRQ();
    void TriggerNMI();

    void InjectKey(char key) override;
    void InjectText(std::string_view text) override;

    void SetOutputCallback(std::function<void(char)> callback) override;
    [[nodiscard]] const LCD& GetLCD() const override;
    [[nodiscard]] const CPU& GetCPU() const override;
    CPU& GetCPU() override;
    [[nodiscard]] const Bus& GetMem() const override;
    Bus& GetMem() override;
    [[nodiscard]] const GPU& GetGPU() const override;
    GPU& GetGPU() override;
    Hardware::MicroDosGPU& GetMicroDosGPU() override;
    [[nodiscard]] const Hardware::MicroDosGPU& GetMicroDosGPU() const override;
    void SetGPUEnabled(bool enabled) override;
    [[nodiscard]] bool IsGPUEnabled() const override;
    void SetRasterBeamSlowMotion(bool enabled) override;
    [[nodiscard]] bool IsRasterBeamSlowMotion() const override;
    void SetSIDEnabled(bool enabled) override;

    void SetESPEnabled(bool enabled) override;
    [[nodiscard]] bool IsESPEnabled() const override;

    void SetSDEnabled(bool enabled) override;
    [[nodiscard]] bool IsSDEnabled() const override;

    Hardware::ESP8266& GetESP8266() override;
    [[nodiscard]] const Hardware::ESP8266& GetESP8266() const override;
    Hardware::ACIA& GetACIA();
    [[nodiscard]] const Hardware::ACIA& GetACIA() const;
    void SetACIAESPBridge(bool enabled) override;
    [[nodiscard]] bool IsACIAESPBridge() const override;

    Hardware::SID& GetSID() override;
    [[nodiscard]] const Hardware::SID& GetSID() const override;
    [[nodiscard]] bool IsSIDEnabled() const override { return rig.sidEnabled; }
    Hardware::VIA& GetVIA();
    Hardware::ROM& GetROM() override;
    Hardware::SDCard& GetSDCard() override;
    Hardware::RAM& GetRAM() override { return rig.ram; }
    [[nodiscard]] const Hardware::SDCard& GetSDCard() const override;
    Hardware::ScriptEngine& GetScriptEngine() override;
    Hardware::BreakpointManager& GetBreakpointManager() override;

    void SetLogicAnalyzerEnabled(bool enabled) override;
    [[nodiscard]] bool IsLogicAnalyzerEnabled() const override;
    Hardware::LogicAnalyzer& GetLogicAnalyzer() override;
    [[nodiscard]] const Hardware::LogicAnalyzer& GetLogicAnalyzer() const override;
    void SampleLogicAnalyzer(Word addr, Byte data, bool rw, bool sync);

    void SetCycleAccurate(bool enabled) override;
    [[nodiscard]] bool IsCycleAccurate() const override;

    void Start() override;
    void Stop() override;
    void Pause() override;
    void Resume() override;
    void WaitUntilSafeToMutate() override;
    [[nodiscard]] bool IsRunning() const override;
    [[nodiscard]] bool IsPaused() const override;
    [[nodiscard]] bool IsHalted() const override;

    [[nodiscard]] uint64_t GetTotalCycles() const override { return rig.totalCycles; }
    [[nodiscard]] uint64_t GetTotalInstructions() const { return rig.totalInstructions; }
    void SetTargetIPS(int ips) override;
    [[nodiscard]] int GetTargetIPS() const override;
    [[nodiscard]] RuntimeStats GetRuntimeStats() const override;

    void SetProfilingEnabled(bool enabled) override;
    void ClearProfiler() override;
    Hardware::SubroutineProfiler& GetSubroutineProfiler() override;
    [[nodiscard]] const Hardware::SubroutineProfiler& GetSubroutineProfiler() const override;
    uint32_t* GetProfilerCounts() override;
    uint32_t* GetProfilerReadCounts() override;
    uint32_t* GetProfilerWriteCounts() override;

    void SetHeatmapEnabled(bool enabled) override;
    void ClearHeatmap() override;
    void DecayHeatmap(uint8_t amount) override;

    void SetAutoReload(bool enabled) override;
    [[nodiscard]] bool IsAutoReloadEnabled() const override;

    [[nodiscard]] SavestateLoadResult GetLastLoadResult() const override;
    [[nodiscard]] const std::string& GetLastLoadVersion() const override;
    [[nodiscard]] const std::string& GetCurrentBinPath() const override;

    void SetCartridge(const Cartridge& cart) override { rig.cartridge = cart; }
    [[nodiscard]] const Cartridge& GetCartridge() const override { return rig.cartridge; }
    Cartridge& GetCartridge() override { return rig.cartridge; }
    void ClearCartridge() override { rig.cartridge = Cartridge(); }

    void SetupHardware();
    void SetRewindSnapshotsEnabled(bool enabled) override;
    void SetRewindInterval(int n);
    [[nodiscard]] int GetRewindInterval() const;
    void ClearRewindBuffer();
    void SaveStateToBuffer();

    EmulationEngine& GetEngine() { return engine; }
    [[nodiscard]] const EmulationEngine& GetEngine() const { return engine; }
    SavestateManager& GetSavestateManager() { return savestateManager; }
    [[nodiscard]] const SavestateManager& GetSavestateManager() const { return savestateManager; }

    int ProcessBatch(int count, bool hooks, bool hasBreakpoints, bool hasComplex, int& batchInstructions,
                     uint64_t& batchCpuCycles, uint64_t& batchGpuCycles, int& stopCode);
    void PublishActiveGpuFrame() noexcept;
    void SaveInternalState(std::ostream& stateStream);
    bool LoadInternalState(std::istream& stateStream);

   private:
    HardwareRig rig;
    Hardware::ScriptEngine scriptEngine;
    EmulationEngine engine;
    SavestateManager savestateManager;
    bool hasError = false;
    std::string lastError;
};

}  // namespace Core

inline const Hardware::LCD& Core::Emulator::GetLCD() const { return rig.lcd; }
inline const Hardware::CPU& Core::Emulator::GetCPU() const { return rig.cpu; }
inline Hardware::CPU& Core::Emulator::GetCPU() { return rig.cpu; }
inline const Hardware::Bus& Core::Emulator::GetMem() const { return rig.bus; }
inline Hardware::Bus& Core::Emulator::GetMem() { return rig.bus; }
inline const Hardware::GPU& Core::Emulator::GetGPU() const { return *rig.activeGpu.load(std::memory_order_relaxed); }
inline Hardware::GPU& Core::Emulator::GetGPU() { return *rig.activeGpu.load(std::memory_order_relaxed); }
inline void Core::Emulator::PublishActiveGpuFrame() noexcept { rig.PublishActiveGpuFrame(); }
inline Hardware::MicroDosGPU& Core::Emulator::GetMicroDosGPU() { return rig.microDosGpu; }
inline const Hardware::MicroDosGPU& Core::Emulator::GetMicroDosGPU() const { return rig.microDosGpu; }
inline void Core::Emulator::SetGPUEnabled(bool enabled) {
    if (rig.gpuEnabled == enabled) {
        return;
    }
    rig.gpuEnabled = enabled;
    SetupHardware();
}
inline bool Core::Emulator::IsGPUEnabled() const { return rig.gpuEnabled; }
inline void Core::Emulator::SetRasterBeamSlowMotion(bool enabled) {
    rig.rasterBeamSlowMotion.store(enabled, std::memory_order_relaxed);
}
inline bool Core::Emulator::IsRasterBeamSlowMotion() const {
    return rig.rasterBeamSlowMotion.load(std::memory_order_relaxed);
}

inline void Core::Emulator::SetESPEnabled(bool enabled) {
    if (rig.espEnabled == enabled) {
        return;
    }
    rig.espEnabled = enabled;
    SetupHardware();
}
inline bool Core::Emulator::IsESPEnabled() const { return rig.espEnabled; }
inline Hardware::ESP8266& Core::Emulator::GetESP8266() { return rig.esp8266; }
inline const Hardware::ESP8266& Core::Emulator::GetESP8266() const { return rig.esp8266; }
inline Hardware::ACIA& Core::Emulator::GetACIA() { return rig.acia; }
inline const Hardware::ACIA& Core::Emulator::GetACIA() const { return rig.acia; }
inline void Core::Emulator::SetACIAESPBridge(bool enabled) { rig.serialBridge.SetACIAESPBridge(enabled); }
inline bool Core::Emulator::IsACIAESPBridge() const { return rig.serialBridge.IsACIAESPBridge(); }

inline void Core::Emulator::SetSDEnabled(bool enabled) {
    if (rig.sdEnabled == enabled) {
        return;
    }
    rig.sdEnabled = enabled;
    SetupHardware();
}
inline bool Core::Emulator::IsSDEnabled() const { return rig.sdEnabled; }

inline Hardware::SID& Core::Emulator::GetSID() { return rig.sid; }
inline const Hardware::SID& Core::Emulator::GetSID() const { return rig.sid; }
inline Hardware::VIA& Core::Emulator::GetVIA() { return rig.via; }
inline Hardware::ROM& Core::Emulator::GetROM() { return rig.rom; }
inline Hardware::SDCard& Core::Emulator::GetSDCard() { return rig.sdcard; }
inline const Hardware::SDCard& Core::Emulator::GetSDCard() const { return rig.sdcard; }
inline Hardware::ScriptEngine& Core::Emulator::GetScriptEngine() { return scriptEngine; }
inline Hardware::BreakpointManager& Core::Emulator::GetBreakpointManager() { return rig.breakpointManager; }

inline void Core::Emulator::SetCycleAccurate(bool enabled) { rig.cpu.SetCycleAccurate(enabled); }
inline bool Core::Emulator::IsCycleAccurate() const { return rig.cpu.IsCycleAccurate(); }

inline void Core::Emulator::Start() { engine.Start(); }
inline void Core::Emulator::Stop() { engine.Stop(); }
inline void Core::Emulator::Pause() { engine.Pause(); }
inline void Core::Emulator::Resume() { engine.Resume(); }
inline void Core::Emulator::WaitUntilSafeToMutate() { engine.WaitUntilSafeToMutate(); }
inline bool Core::Emulator::IsRunning() const { return engine.IsRunning(); }
inline bool Core::Emulator::IsPaused() const { return engine.IsPaused(); }
inline bool Core::Emulator::IsHalted() const { return engine.IsHalted(); }

inline void Core::Emulator::SetTargetIPS(int ips) { engine.SetTargetIPS(ips); }
inline int Core::Emulator::GetTargetIPS() const { return engine.GetTargetIPS(); }
inline Core::Emulator::RuntimeStats Core::Emulator::GetRuntimeStats() const { return engine.GetRuntimeStats(); }

inline void Core::Emulator::SetProfilingEnabled(bool enabled) {
    rig.bus.SetProfilingEnabled(enabled);
    rig.subroutineProfiler.SetEnabled(enabled);
}
inline void Core::Emulator::ClearProfiler() {
    rig.bus.ClearProfiler();
    rig.subroutineProfiler.Clear();
}
inline Hardware::SubroutineProfiler& Core::Emulator::GetSubroutineProfiler() { return rig.subroutineProfiler; }
inline const Hardware::SubroutineProfiler& Core::Emulator::GetSubroutineProfiler() const {
    return rig.subroutineProfiler;
}
inline uint32_t* Core::Emulator::GetProfilerCounts() { return rig.bus.GetProfilerCounts(); }
inline uint32_t* Core::Emulator::GetProfilerReadCounts() { return rig.bus.GetProfilerReadCounts(); }
inline uint32_t* Core::Emulator::GetProfilerWriteCounts() { return rig.bus.GetProfilerWriteCounts(); }

inline void Core::Emulator::SetHeatmapEnabled(bool enabled) { rig.bus.SetHeatmapEnabled(enabled); }
inline void Core::Emulator::ClearHeatmap() { rig.bus.ClearHeatmap(); }
inline void Core::Emulator::DecayHeatmap(uint8_t amount) { rig.bus.DecayHeatmap(amount); }

inline void Core::Emulator::SetAutoReload(bool enabled) { engine.SetAutoReload(enabled); }
inline bool Core::Emulator::IsAutoReloadEnabled() const { return engine.IsAutoReloadEnabled(); }

inline Core::SavestateLoadResult Core::Emulator::GetLastLoadResult() const { return savestateManager.GetLastLoadResult(); }
inline const std::string& Core::Emulator::GetLastLoadVersion() const { return savestateManager.GetLastLoadVersion(); }
inline const std::string& Core::Emulator::GetCurrentBinPath() const { return rig.currentBinPath; }

inline bool Core::Emulator::SaveState(const std::string& filename) { return savestateManager.SaveState(filename); }
inline bool Core::Emulator::LoadState(const std::string& filename, bool forceLoad) {
    return savestateManager.LoadState(filename, forceLoad);
}
inline void Core::Emulator::Rewind() { savestateManager.Rewind(); }
inline bool Core::Emulator::CanRewind() const { return savestateManager.CanRewind(); }
inline void Core::Emulator::StepBack() { savestateManager.StepBack(); }

inline void Core::Emulator::SetRewindInterval(int n) { savestateManager.SetRewindInterval(n); }
inline int Core::Emulator::GetRewindInterval() const { return savestateManager.GetRewindInterval(); }
inline void Core::Emulator::ClearRewindBuffer() { savestateManager.ClearRewindBuffer(); }
inline void Core::Emulator::SetRewindSnapshotsEnabled(bool enabled) { savestateManager.SetRewindSnapshotsEnabled(enabled); }
inline void Core::Emulator::SaveStateToBuffer() { savestateManager.SaveStateToBuffer(); }

inline void Core::Emulator::SetLogicAnalyzerEnabled(bool enabled) {
    if (enabled) {
        rig.logicAnalyzer.EnsureAllocated();
    }
    rig.logicAnalyzerEnabled.store(enabled, std::memory_order_relaxed);
}
inline bool Core::Emulator::IsLogicAnalyzerEnabled() const {
    return rig.logicAnalyzerEnabled.load(std::memory_order_relaxed);
}
inline Hardware::LogicAnalyzer& Core::Emulator::GetLogicAnalyzer() { return rig.logicAnalyzer; }
inline const Hardware::LogicAnalyzer& Core::Emulator::GetLogicAnalyzer() const { return rig.logicAnalyzer; }
inline void Core::Emulator::SampleLogicAnalyzer(Word addr, Byte data, bool rw, bool sync) {
    LogicAnalyzerSampler::Sample(rig, addr, data, rw, sync);
}
