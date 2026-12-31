#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Core/SPSCQueue.h"
#include "Hardware/Audio/ADSRBugMonitor.h"
#include "Hardware/Audio/Oscillator.h"
#include "Hardware/Audio/SIDFilter.h"
#include "Hardware/Audio/SIDResampler.h"
#include "Hardware/Audio/SIDAudioSink.h"
#include "Hardware/Audio/SIDTrackerLogger.h"

namespace Hardware {


struct SIDProfilingStats {
    std::uint64_t clockCount = 0;
    std::uint64_t oscillatorNanoseconds = 0;
    std::uint64_t envelopeNanoseconds = 0;
    std::uint64_t filterNanoseconds = 0;
    std::uint64_t resamplerNanoseconds = 0;
    std::uint64_t outputNanoseconds = 0;
};

class SID final : public IBusDevice {
   public:
    static constexpr int MAX_SID_VOICES = static_cast<int>(SidConstants::kMaxVoices);
    static constexpr double SID_NATIVE_RATE = SidConstants::kNativeClockNtscHz;
    
    SID();
    ~SID() override;
    SID(const SID&) = delete;
    SID& operator=(const SID&) = delete;
    SID(SID&&) = delete;
    SID& operator=(SID&&) = delete;

    void Init(int sampleRate = SidConstants::kDefaultSampleRate);
    void SetCpuClockRate(double rate);
    void Close();
    void Reset() override;
    Byte Read(Word addr) override;
    void Write(Word addr, Byte data) override;
    void EnqueueUIWrite(Word addr, Byte data) noexcept;
    std::string GetName() const override;

    void EnableSound(bool enable);
    void SetEmulationPaused(bool paused);
    void SetModel(SIDModel model);
    SIDModel GetModel() const;

    bool IsSoundEnabled() const;

    const Oscillator& GetVoice(int index) const;

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;
    void Clock() {
        if (isDormant.load(std::memory_order_relaxed)) [[likely]] {
            return;
        }
        const uint64_t rate = cpuClockRateInt.load(std::memory_order_relaxed);
        if (rate == static_cast<uint64_t>(SID_NATIVE_RATE)) [[likely]] {
            ClockBatch(1U);
            return;
        }
        uint64_t acc = sidCycleAccumulator + static_cast<uint64_t>(SID_NATIVE_RATE);
        uint32_t ticks = 0U;
        while (acc >= rate) {
            acc -= rate;
            ++ticks;
        }
        sidCycleAccumulator = acc;
        if (ticks != 0U) {
            ClockBatch(ticks);
        }
    }

    void Clock(uint32_t cycles) {
        if (isDormant.load(std::memory_order_relaxed)) [[likely]] {
            return;
        }
        const uint64_t rate = cpuClockRateInt.load(std::memory_order_relaxed);
        if (rate == static_cast<uint64_t>(SID_NATIVE_RATE)) [[likely]] {
            ClockBatch(cycles);
            return;
        }
        uint64_t acc = sidCycleAccumulator + (static_cast<uint64_t>(SID_NATIVE_RATE) * cycles);
        uint32_t ticks = 0U;
        if (acc >= rate) {
            ticks = static_cast<uint32_t>(acc / rate);
            acc %= rate;
        }
        sidCycleAccumulator = acc;
        if (ticks != 0U) {
            ClockBatch(ticks);
        }
    }

    void StartRecording(const std::string& filename);
    void StopRecording();
    bool IsRecording() const;
    void SetAudioCallback(std::function<void(const int16_t*, int)> callback);
    void ClearAudioCallback();
    void SetProfilingEnabled(bool enabled);
    void ClearProfilingStats();
    SIDProfilingStats GetProfilingStats() const;

    void SetVoiceMute(int index, bool mute);
    [[nodiscard]] bool IsVoiceMuted(int index) const;
    void SetVoiceSolo(int index, bool solo);
    [[nodiscard]] bool IsVoiceSolo(int index) const;
    void GetAudioSnapshot(std::span<float> outBuffer) const;
    [[nodiscard]] const std::array<std::uint8_t, 0x20>& GetRegisters() const { return registers; }
    [[nodiscard]] uint8_t GetRegister(size_t reg) const { return registers[reg & 0x1FU]; }
    void GetTrackerLog(std::vector<SIDTrackerFrame>& outLog) const;
    void ClearTrackerLog();
    void SetTrackerLoggingEnabled(bool enabled) noexcept;

   private:
    struct UIWriteCommand {
        Word addr = 0;
        Byte data = 0;
    };

    static constexpr uint8_t CTRL_UI_WRITE = 1U << 0U;
    static constexpr uint8_t CTRL_RESAMPLER_CLEAR = 1U << 1U;
    static constexpr uint8_t CTRL_MODEL_SYNC = 1U << 2U;
    static constexpr uint8_t CTRL_DORMANT_CHECK = 1U << 3U;

    // Hot CL 0 scalars (vptr + hot fields <= 64 B)
    uint64_t clockCounter = 0;
    uint64_t sidCycleAccumulator = 0;
    uint64_t nextTrackerFrameClock = SidConstants::kDefaultTrackerFramePeriod;
    std::atomic<uint64_t> cpuClockRateInt{static_cast<uint64_t>(kDefaultCpuClockHz)};
    std::atomic<bool> isDormant{true};
    std::atomic<bool> soundEnabled{false};
    std::atomic<bool> emulationPaused{true};
    std::atomic<SIDModel> model{SIDModel::MOS8580};
    std::atomic<bool> profilingEnabled{false};
    std::atomic<uint8_t> effectiveVoiceMask{0x07};
    std::atomic<uint8_t> pendingControlFlags{0};
    uint8_t gateDirtyMask = 0;
    std::uint8_t volumeRegister{0};
    std::uint8_t filterFiltMask{0};
    std::uint8_t filterMode{0};
    uint8_t voice3OscOutput = 0;
    uint8_t voice3EnvOutput = 0;

    // Hot CL 1+ synthesis state
    std::array<Oscillator, MAX_SID_VOICES> voices{};
    SIDFilter filter;
    SIDResampler resampler;

    // Cold section isolated from 1 MHz synthesis cache lines
    alignas(64) uint64_t dormantClockAnchor = 0;
    std::atomic<uint64_t> trackerFramePeriod{SidConstants::kDefaultTrackerFramePeriod};
    std::atomic<uint64_t> twoFramesClocks{33333};
    std::array<std::uint8_t, 0x20> registers{};
    std::array<ADSRBugMonitor, MAX_SID_VOICES> adsrBugMonitors{};
    SPSCQueue<UIWriteCommand, 64> uiWriteQueue;
    std::atomic<uint8_t> voiceMuteMask{0};
    std::atomic<uint8_t> voiceSoloMask{0};
    SIDAudioSink audioSink;
    SIDTrackerLogger trackerLogger;
    mutable std::mutex sidMutex;
    SIDProfilingStats profilingStats;

    void ClockBatch(uint32_t sidTicks);
    template <bool Profiled, SIDModel Model>
    void ClockBatchImpl(uint32_t sidTicks);
    template <bool Profiled, SIDModel Model>
    void ClockModel(bool sndEnabled, uint8_t voiceMask, uint8_t filtMask, uint8_t fMode);
    void ProcessPendingControlFlags() noexcept;
    void ProcessPendingUIWrites() noexcept;
    void UpdateEffectiveVoiceMask() noexcept;
    void SetVoiceFlag(std::atomic<uint8_t>& mask, int index, bool enabled) noexcept;
    [[nodiscard]] static bool GetVoiceFlag(const std::atomic<uint8_t>& mask, int index) noexcept;
    void ResumeAudioPlayback();
    void UpdateAudioState();
    void UpdateDormantState();
    void SyncDormantEnvelopes();
    void UpdateFilterCoefficients();
    void FlushAvailableOutput();
};

}  // namespace Hardware

inline std::string Hardware::SID::GetName() const { return "SID"; }
inline bool Hardware::SID::IsSoundEnabled() const { return soundEnabled.load(std::memory_order_relaxed); }
inline const Hardware::Oscillator& Hardware::SID::GetVoice(int index) const {
    return voices[static_cast<std::size_t>(index) % MAX_SID_VOICES];
}

inline void Hardware::SID::UpdateEffectiveVoiceMask() noexcept {
    const uint8_t solo = voiceSoloMask.load(std::memory_order_relaxed) & 0x07U;
    const uint8_t mute = voiceMuteMask.load(std::memory_order_relaxed) & 0x07U;
    const uint8_t base = (solo != 0U) ? solo : 0x07U;
    effectiveVoiceMask.store(static_cast<uint8_t>(base & ~mute), std::memory_order_release);
}

inline void Hardware::SID::SetVoiceFlag(std::atomic<uint8_t>& mask, int index, bool enabled) noexcept {
    if (index < 0 || index >= MAX_SID_VOICES) {
        return;
    }
    const auto bit = static_cast<uint8_t>(1U << static_cast<unsigned int>(index));
    if (enabled) {
        mask.fetch_or(bit, std::memory_order_relaxed);
    } else {
        mask.fetch_and(static_cast<uint8_t>(~bit), std::memory_order_relaxed);
    }
    UpdateEffectiveVoiceMask();
}

inline bool Hardware::SID::GetVoiceFlag(const std::atomic<uint8_t>& mask, int index) noexcept {
    if (index < 0 || index >= MAX_SID_VOICES) {
        return false;
    }
    return (mask.load(std::memory_order_relaxed) & (1U << static_cast<unsigned int>(index))) != 0U;
}

inline void Hardware::SID::SetVoiceMute(int index, bool mute) {
    SetVoiceFlag(voiceMuteMask, index, mute);
}

inline bool Hardware::SID::IsVoiceMuted(int index) const {
    return GetVoiceFlag(voiceMuteMask, index);
}

inline void Hardware::SID::SetVoiceSolo(int index, bool solo) {
    SetVoiceFlag(voiceSoloMask, index, solo);
}

inline bool Hardware::SID::IsVoiceSolo(int index) const {
    return GetVoiceFlag(voiceSoloMask, index);
}
