#include "Hardware/Audio/SID.h"
#include "Hardware/Core/ISerializable.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <istream>
#include <mutex>
#include <numbers>
#include <ostream>
#include <vector>

namespace Hardware {

namespace {

template <bool Enabled>
struct ScopedStageTimer {
    explicit constexpr ScopedStageTimer(std::uint64_t& /*target*/) noexcept {}
    static constexpr void Stop() noexcept {}
};

template <>
struct ScopedStageTimer<true> {
    std::uint64_t* target = nullptr;
    std::chrono::steady_clock::time_point start;
    bool stopped = false;

    explicit ScopedStageTimer(std::uint64_t& targetNs) noexcept
        : target(&targetNs), start(std::chrono::steady_clock::now()) {}

    ScopedStageTimer(const ScopedStageTimer&) = delete;
    ScopedStageTimer& operator=(const ScopedStageTimer&) = delete;
    ScopedStageTimer(ScopedStageTimer&&) = delete;
    ScopedStageTimer& operator=(ScopedStageTimer&&) = delete;

    void Stop() noexcept {
        if (!stopped && target != nullptr) {
            stopped = true;
            *target += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count());
        }
    }

    ~ScopedStageTimer() { Stop(); }
};

}  // namespace

SID::SID() {
    for (std::size_t i = 0; i < MAX_SID_VOICES; ++i) {
        voices[i].adsrBugMonitor = &adsrBugMonitors[i];
    }
    Reset();
}

SID::~SID() { Close(); }

void SID::Close() {
    audioSink.Close();
}

void SID::Init(int sampleRate) {
    resampler.SetRates(SID_NATIVE_RATE, static_cast<double>(sampleRate));
    audioSink.Init(sampleRate);
}

void SID::SetCpuClockRate(double rate) {
    if (rate <= 0.0) {
        return;
    }

    uint64_t newRate = static_cast<uint64_t>(rate);
    if (newRate == 0) {
        newRate = 1000000;
    }
    if (newRate == cpuClockRateInt.load(std::memory_order_relaxed)) {
        return;
    }
    cpuClockRateInt.store(newRate, std::memory_order_relaxed);
    trackerFramePeriod.store(newRate / 60ULL, std::memory_order_relaxed);
    twoFramesClocks.store((2ULL * newRate) / 60ULL, std::memory_order_relaxed);
}

void SID::SetClockRate(double newClockRate) {
    SetCpuClockRate(newClockRate);
}

void SID::SyncDormantEnvelopes() {
    if (!isDormant.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t elapsed = clockCounter - dormantClockAnchor;
    if (elapsed > 0) {
        for (auto& voice : voices) {
            voice.env.AdvanceDormant(elapsed);
        }
    }
    dormantClockAnchor = clockCounter;
}

void SID::UpdateDormantState() {
    const Oscillator* const v = voices.data();
    const bool voicesSilent = v[0].IsSilent() && v[1].IsSilent() && v[2].IsSilent();
    const bool recording = audioSink.IsRecording();
    const SIDModel activeModel = model.load(std::memory_order_relaxed);
    const bool canBeDormant = voicesSilent && !profilingEnabled.load(std::memory_order_relaxed) && !recording &&
                              !audioSink.HasAudioCallback() &&
                              (activeModel != SIDModel::MOS6581 || (volumeRegister & 0x0F) == 0) &&
                              filter.IsSilent();
    const bool wasDormant = isDormant.load(std::memory_order_relaxed);
    if (canBeDormant && !wasDormant) {
        dormantClockAnchor = clockCounter;
    } else if (!canBeDormant && wasDormant) {
        SyncDormantEnvelopes();
    }
    isDormant.store(canBeDormant, std::memory_order_relaxed);
}

void SID::Reset() {
    std::lock_guard<std::mutex> lock(sidMutex);
    registers.fill(0);
    for (std::size_t i = 0; i < MAX_SID_VOICES; ++i) {
        voices[i].Reset();
        adsrBugMonitors[i].Reset();
    }
    volumeRegister = 0;
    filterFiltMask = 0;
    filterMode = 0;
    filter.Reset();
    filter.UpdateVolumeAndMode(0, model.load(std::memory_order_relaxed));
    clockCounter = 0;
    dormantClockAnchor = 0;
    sidCycleAccumulator = 0;
    nextTrackerFrameClock = trackerFramePeriod.load(std::memory_order_relaxed);
    pendingControlFlags.store(0U, std::memory_order_relaxed);
    gateDirtyMask = 0U;
    isDormant.store(false, std::memory_order_relaxed);
    resampler.Clear();
    trackerLogger.Reset();
    audioSink.Reset();
    UpdateDormantState();
}

void SID::SetModel(SIDModel newModel) {
    if (model.load(std::memory_order_relaxed) == newModel) {
        return;
    }
    model.store(newModel, std::memory_order_relaxed);
    pendingControlFlags.fetch_or(CTRL_MODEL_SYNC, std::memory_order_release);
    isDormant.store(false, std::memory_order_release);
}

SIDModel SID::GetModel() const {
    return model.load(std::memory_order_relaxed);
}

void SID::EnableSound(bool enable) {
    std::lock_guard<std::mutex> lock(sidMutex);

    const bool wasEnabled = soundEnabled.load(std::memory_order_relaxed);
    if (!wasEnabled && enable) {
        pendingControlFlags.fetch_or(CTRL_RESAMPLER_CLEAR, std::memory_order_release);
        filter.MarkDirty();
        audioSink.ClearAudioStream();
    }

    soundEnabled.store(enable, std::memory_order_relaxed);
    const bool paused = emulationPaused.load(std::memory_order_relaxed);
    if (enable && !paused) {
        audioSink.OnResumePlayback(enable);
    }

    UpdateAudioState();
}

void SID::SetEmulationPaused(bool paused) {
    std::lock_guard<std::mutex> lock(sidMutex);

    const bool wasPaused = emulationPaused.load(std::memory_order_relaxed);
    if (wasPaused == paused) {
        return;
    }

    if (wasPaused && !paused) {
        // Prevent audio pop on unpause
        pendingControlFlags.fetch_or(CTRL_RESAMPLER_CLEAR, std::memory_order_release);
        audioSink.ClearAudioStream();
    }

    emulationPaused.store(paused, std::memory_order_relaxed);
    const bool snd = soundEnabled.load(std::memory_order_relaxed);
    if (!paused && snd) {
        audioSink.OnResumePlayback(snd);
    }
    UpdateAudioState();
}

void SID::UpdateAudioState() {
    audioSink.UpdateAudioState(soundEnabled.load(std::memory_order_relaxed),
                               emulationPaused.load(std::memory_order_relaxed));
}

Byte SID::Read(Word addr) {
    uint8_t reg = addr & 0x1F;
    if (reg == 0x19 || reg == 0x1A) return 0xFF;
    if (reg == 0x1B) return voice3OscOutput;
    if (reg == 0x1C) return voice3EnvOutput;
    return registers[reg];
}

void SID::EnqueueUIWrite(Word addr, Byte data) noexcept {
    if (uiWriteQueue.push(UIWriteCommand{addr, data})) {
        pendingControlFlags.fetch_or(CTRL_UI_WRITE, std::memory_order_release);
        isDormant.store(false, std::memory_order_release);
    }
}

void SID::ProcessPendingUIWrites() noexcept {
    UIWriteCommand cmd;
    while (uiWriteQueue.pop(cmd)) {
        Write(cmd.addr, cmd.data);
    }
}

void SID::Write(Word addr, Byte data) {
    SyncDormantEnvelopes();
    uint8_t reg = addr & 0x1F;
    uint8_t* const regs = registers.data();
    const uint8_t prevVal = regs[reg];
    regs[reg] = data;

    trackerLogger.LogWrite(reg, data, emulationPaused.load(std::memory_order_relaxed));

    if (reg < 0x15) {
        const std::size_t voiceIdx = reg / 7U;
        const std::size_t regOffset = voiceIdx * 7U;
        const std::size_t localReg = reg - regOffset;
        const auto voiceRegs = std::span<const uint8_t>(registers).subspan(regOffset).first<7>();
        if (voices[voiceIdx].ApplyVoiceRegisters(voiceRegs, localReg)) {
            adsrBugMonitors[voiceIdx].MarkHardRestart();
        }
        const bool newGate = (voices[voiceIdx].control & 0x01U) != 0U;
        if (newGate != voices[voiceIdx].env.gate) {
            gateDirtyMask |= static_cast<uint8_t>(1U << voiceIdx);
        } else {
            gateDirtyMask &= static_cast<uint8_t>(~(1U << voiceIdx));
        }
        UpdateDormantState();
        return;
    }

    if (reg == 0x18) {
        volumeRegister = data & 0x0F;
        filterMode = data & 0xF0;
        filter.UpdateVolumeAndMode(data, model.load(std::memory_order_relaxed));
    } else if (reg == 0x17) {
        filterFiltMask = data & 0x0F;
        if ((prevVal & 0xF0U) != (data & 0xF0U)) {
            filter.MarkDirty();
        }
    } else if (reg == 0x15 || reg == 0x16) {
        filter.MarkDirty();
    }
    UpdateDormantState();
}

void SID::UpdateFilterCoefficients() {
    const uint16_t fc = (registers[0x15] & 0x07U) | (static_cast<uint16_t>(registers[0x16]) << 3U);
    const uint8_t resFilt = registers[0x17];
    const uint8_t res = (resFilt >> 4U) & 0x0FU;
    filter.UpdateFilterCoefficients(fc, res, model.load(std::memory_order_relaxed));
}

void SID::FlushAvailableOutput() {
    audioSink.FlushAvailableOutput(resampler, emulationPaused.load(std::memory_order_relaxed),
                                   soundEnabled.load(std::memory_order_relaxed));
}

void SID::ProcessPendingControlFlags() noexcept {
    if (pendingControlFlags.load(std::memory_order_relaxed) == 0U) [[likely]] {
        return;
    }
    const uint8_t flags = pendingControlFlags.exchange(0U, std::memory_order_acq_rel);
    if ((flags & CTRL_UI_WRITE) != 0U) {
        ProcessPendingUIWrites();
    }
    if ((flags & CTRL_RESAMPLER_CLEAR) != 0U) {
        resampler.Clear();
        filter.ClearDcBlocker();
        audioSink.ClearSampleBuffer();
    }
    if ((flags & CTRL_MODEL_SYNC) != 0U) {
        const SIDModel activeModel = model.load(std::memory_order_relaxed);
        filter.UpdateVolumeAndMode(registers[0x18], activeModel);
        filter.MarkDirty();
        UpdateDormantState();
    }
    if ((flags & CTRL_DORMANT_CHECK) != 0U) {
        UpdateDormantState();
    }
}

template <bool Profiled, SIDModel Model>
void SID::ClockModel(bool sndEnabled, uint8_t voiceMask, uint8_t filtMask, uint8_t fMode) {
    clockCounter++;

    Oscillator* const v = voices.data();
    {
        const ScopedStageTimer<Profiled> oscTimer(profilingStats.oscillatorNanoseconds);
        v[0].Next<Model>(v[2]);
        v[1].Next<Model>(v[0]);
        v[2].Next<Model>(v[1]);
    }

    {
        const ScopedStageTimer<Profiled> envTimer(profilingStats.envelopeNanoseconds);
        if (gateDirtyMask != 0U) [[unlikely]] {
            const uint8_t dirty = gateDirtyMask;
            gateDirtyMask = 0U;
            for (std::size_t i = 0; i < 3; ++i) {
                if ((dirty & (1U << i)) != 0U) {
                    const bool newGate = (v[i].control & 0x01U) != 0U;
                    const bool oldGate = v[i].env.gate;
                    if (oldGate != newGate) {
                        if (oldGate) {
                            const bool hardRestart = v[i].env.IsHardRestartTarget();
                            adsrBugMonitors[i].OnGateOff(clockCounter, hardRestart);
                        } else {
                            const uint64_t twoFrames = twoFramesClocks.load(std::memory_order_relaxed);
                            const bool isAttackZero =
                                (v[i].env.rateCounter > RATE_COUNTER_PERIODS[v[i].env.targetAttackRate & 0x0F]);
                            adsrBugMonitors[i].OnGateOn(clockCounter, twoFrames, isAttackZero);
                        }
                        v[i].env.Update(newGate);
                        continue;
                    }
                }
                v[i].env.ClockRateCounter();
            }
        } else {
            v[0].env.ClockRateCounter();
            v[1].env.ClockRateCounter();
            v[2].env.ClockRateCounter();
        }
        if constexpr (Profiled) {
            ++profilingStats.clockCount;
        }
    }

    voice3OscOutput = static_cast<uint8_t>((v[2].oscOutput >> 4) & 0xFF);
    voice3EnvOutput = v[2].env.level;

    const uint16_t envOr = v[0].env.level | v[1].env.level | v[2].env.level;

    if (!sndEnabled) {
        if (envOr == 0) {
            if (!filter.IsSilent()) {
                filter.Reset();
                filter.UpdateVolumeAndMode(static_cast<uint8_t>(volumeRegister | fMode), Model);
                UpdateDormantState();
            } else if ((v[0].frequency | v[1].frequency | v[2].frequency) == 0U) {
                UpdateDormantState();
            }
        }
        return;
    }

    ScopedStageTimer<Profiled> filterTimer(profilingStats.filterNanoseconds);

    if (filter.filterCoefficientsDirty) [[unlikely]] {
        UpdateFilterCoefficients();
    }

    const uint8_t currentVolume = volumeRegister & 0x0FU;
    if (envOr == 0 && (Model != SIDModel::MOS6581 || currentVolume == 0) &&
        filter.IsSilent()) [[unlikely]] {
        filterTimer.Stop();
        bool hasOutput = false;
        {
            const ScopedStageTimer<Profiled> resamplerTimer(profilingStats.resamplerNanoseconds);
            hasOutput = resampler.PushSample(0.0);
        }
        {
            const ScopedStageTimer<Profiled> outputTimer(profilingStats.outputNanoseconds);
            if (hasOutput) [[unlikely]] {
                FlushAvailableOutput();
            }
        }
        return;
    }

    int32_t filteredInt = 0;
    int32_t directInt = 0;

    if ((voiceMask & 0x01U) != 0U && v[0].env.level != 0U) {
        const int32_t sample = (static_cast<int32_t>(v[0].oscOutput) - 2048) * static_cast<int32_t>(v[0].env.level);
        if ((filtMask & 0x01U) != 0U) {
            filteredInt += sample;
        } else {
            directInt += sample;
        }
    }
    if ((voiceMask & 0x02U) != 0U && v[1].env.level != 0U) {
        const int32_t sample = (static_cast<int32_t>(v[1].oscOutput) - 2048) * static_cast<int32_t>(v[1].env.level);
        if ((filtMask & 0x02U) != 0U) {
            filteredInt += sample;
        } else {
            directInt += sample;
        }
    }
    if ((voiceMask & 0x04U) != 0U && v[2].env.level != 0U) {
        const int32_t sample = (static_cast<int32_t>(v[2].oscOutput) - 2048) * static_cast<int32_t>(v[2].env.level);
        if ((filtMask & 0x04U) != 0U) {
            filteredInt += sample;
        } else if ((fMode & 0x80U) == 0U) {
            directInt += sample;
        }
    }

    static constexpr float INV_VOICE_SCALE = 1.0F / (2048.0F * 255.0F);
    const float filteredInput = static_cast<float>(filteredInt) * INV_VOICE_SCALE;
    const float directOutput = static_cast<float>(directInt) * INV_VOICE_SCALE;

    const double filteredMix = filter.Process<Model>(filteredInput, directOutput, envOr == 0);
    if (envOr == 0 && filteredMix == 0.0) [[unlikely]] {
        UpdateDormantState();
    }

    filterTimer.Stop();
    bool hasOutput = false;
    {
        const ScopedStageTimer<Profiled> resamplerTimer(profilingStats.resamplerNanoseconds);
        hasOutput = resampler.PushSample(filteredMix);
    }
    {
        const ScopedStageTimer<Profiled> outputTimer(profilingStats.outputNanoseconds);
        if (hasOutput) [[unlikely]] {
            FlushAvailableOutput();
        }
    }
}

template <bool Profiled, SIDModel Model>
void SID::ClockBatchImpl(uint32_t sidTicks) {
    const bool sndEnabled = soundEnabled.load(std::memory_order_relaxed);
    const uint8_t voiceMask = effectiveVoiceMask.load(std::memory_order_relaxed);
    const uint8_t filtMask = filterFiltMask;
    const uint8_t fMode = filterMode;
    uint64_t nextTracker = nextTrackerFrameClock;

    for (uint32_t t = 0U; t < sidTicks; ++t) {
        if (clockCounter >= nextTracker) [[unlikely]] {
            const uint64_t period = trackerFramePeriod.load(std::memory_order_relaxed);
            nextTracker = clockCounter + (period > 0ULL ? period : 16666ULL);
            nextTrackerFrameClock = nextTracker;
            trackerLogger.CommitFrame();
        }

        ClockModel<Profiled, Model>(sndEnabled, voiceMask, filtMask, fMode);

        if (isDormant.load(std::memory_order_relaxed)) [[unlikely]] {
            return;
        }
    }
}

void SID::ClockBatch(uint32_t sidTicks) {
    if (sidTicks == 0U) [[unlikely]] {
        return;
    }
    ProcessPendingControlFlags();
    if (isDormant.load(std::memory_order_relaxed)) [[unlikely]] {
        return;
    }
    if (profilingEnabled.load(std::memory_order_relaxed)) [[unlikely]] {
        if (model.load(std::memory_order_relaxed) == SIDModel::MOS6581) {
            ClockBatchImpl<true, SIDModel::MOS6581>(sidTicks);
        } else {
            ClockBatchImpl<true, SIDModel::MOS8580>(sidTicks);
        }
        return;
    }
    if (model.load(std::memory_order_relaxed) == SIDModel::MOS6581) {
        ClockBatchImpl<false, SIDModel::MOS6581>(sidTicks);
    } else {
        ClockBatchImpl<false, SIDModel::MOS8580>(sidTicks);
    }
}

bool SID::SaveState(std::ostream& out) const {
    std::lock_guard<std::mutex> lock(sidMutex);
    const uint64_t dormantElapsed = isDormant.load(std::memory_order_relaxed)
                                        ? (clockCounter - dormantClockAnchor)
                                        : 0ULL;
    ISerializable::Serialize(out, registers);
    for (const auto& voice : voices) {
        voice.SaveState(out, dormantElapsed);
    }
    ISerializable::Serialize(out, volumeRegister);
    const bool snd = soundEnabled.load(std::memory_order_relaxed);
    const bool paused = emulationPaused.load(std::memory_order_relaxed);
    ISerializable::Serialize(out, snd);
    ISerializable::Serialize(out, paused);
    filter.SaveState(out);

    const uint8_t mod = static_cast<uint8_t>(model.load(std::memory_order_relaxed));
    ISerializable::Serialize(out, mod);
    return out.good();
}

bool SID::LoadState(std::istream& inStream) {
    std::lock_guard<std::mutex> lock(sidMutex);
    ISerializable::Deserialize(inStream, registers);
    for (auto& voice : voices) {
        voice.LoadState(inStream);
    }
    ISerializable::Deserialize(inStream, volumeRegister);
    bool snd = false;
    bool paused = true;
    ISerializable::Deserialize(inStream, snd);
    ISerializable::Deserialize(inStream, paused);
    soundEnabled.store(snd, std::memory_order_relaxed);
    emulationPaused.store(paused, std::memory_order_relaxed);
    filter.LoadState(inStream);

    uint8_t mod = 0;
    if (!inStream.eof()) {
        ISerializable::Deserialize(inStream, mod);
        model.store(static_cast<SIDModel>(mod), std::memory_order_relaxed);
    }
    filterFiltMask = registers[0x17] & 0x0F;
    filterMode = registers[0x18] & 0xF0;
    gateDirtyMask = 0U;
    for (std::size_t i = 0; i < MAX_SID_VOICES; ++i) {
        if (((voices[i].control & 0x01U) != 0U) != voices[i].env.gate) {
            gateDirtyMask |= static_cast<uint8_t>(1U << i);
        }
    }
    filter.UpdateVolumeAndMode(registers[0x18], model.load(std::memory_order_relaxed));
    UpdateFilterCoefficients();
    isDormant.store(false, std::memory_order_relaxed);
    UpdateDormantState();
    UpdateAudioState();
    return inStream.good();
}

void SID::StartRecording(const std::string& filename) {
    audioSink.StartRecording(filename, emulationPaused.load(std::memory_order_relaxed),
                             soundEnabled.load(std::memory_order_relaxed));
    isDormant.store(false, std::memory_order_release);
}

void SID::StopRecording() {
    audioSink.StopRecording();
    pendingControlFlags.fetch_or(CTRL_DORMANT_CHECK, std::memory_order_release);
}

bool SID::IsRecording() const {
    return audioSink.IsRecording();
}

void SID::SetAudioCallback(std::function<void(const int16_t*, int)> callback) {
    audioSink.SetAudioCallback(std::move(callback));
    isDormant.store(false, std::memory_order_release);
}

void SID::ClearAudioCallback() {
    audioSink.ClearAudioCallback();
    pendingControlFlags.fetch_or(CTRL_DORMANT_CHECK, std::memory_order_release);
}

void SID::SetProfilingEnabled(bool enabled) {
    profilingEnabled.store(enabled, std::memory_order_relaxed);
    if (enabled) {
        isDormant.store(false, std::memory_order_release);
    } else {
        pendingControlFlags.fetch_or(CTRL_DORMANT_CHECK, std::memory_order_release);
    }
}

void SID::ClearProfilingStats() {
    profilingStats = {};
}

SIDProfilingStats SID::GetProfilingStats() const {
    return profilingStats;
}

void SID::GetAudioSnapshot(std::span<float> outBuffer) const {
    audioSink.GetAudioSnapshot(outBuffer);
}

void SID::GetTrackerLog(std::vector<SIDTrackerFrame>& outLog) const {
    trackerLogger.GetTrackerLog(outLog);
}

void SID::ClearTrackerLog() {
    trackerLogger.Clear();
}

void SID::SetTrackerLoggingEnabled(bool enabled) noexcept {
    trackerLogger.SetEnabled(enabled);
}

}  // namespace Hardware
