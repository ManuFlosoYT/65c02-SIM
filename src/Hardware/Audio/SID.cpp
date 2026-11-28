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
            if (voice.env.ratePeriod > 0) {
                voice.env.rateCounter = static_cast<uint16_t>(
                    (static_cast<uint64_t>(voice.env.rateCounter) + elapsed) % voice.env.ratePeriod);
            }
        }
    }
    dormantClockAnchor = clockCounter;
}

void SID::UpdateDormantState() {
    const Oscillator* const v = voices.data();
    const bool voicesSilent =
        (v[0].frequency == 0 && (v[0].control & 0x01) == 0 && v[0].env.holdZero && v[0].env.level == 0) &&
        (v[1].frequency == 0 && (v[1].control & 0x01) == 0 && v[1].env.holdZero && v[1].env.level == 0) &&
        (v[2].frequency == 0 && (v[2].control & 0x01) == 0 && v[2].env.holdZero && v[2].env.level == 0);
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
        auto& voice = voices[i];
        voice.accumulator = 0;
        voice.frequency = 0;
        voice.pulseWidth = 0;
        voice.control = 0;
        voice.noiseShift = 0x7FFFF8;
        voice.cachedNoiseOutput = Oscillator::ExtractNoiseOutput(0x7FFFF8);
        voice.env.state = ADSREnvelope::RELEASE;
        voice.env.level = 0;
        voice.env.rateCounter = 0;
        voice.env.ratePeriod = RATE_COUNTER_PERIODS[0];
        voice.env.exponentialCounter = 0;
        voice.env.exponentialCounterPeriod = 1;
        voice.env.holdZero = true;
        voice.env.gate = false;
        voice.env.attackRate = 0;
        voice.env.decayRate = 0;
        voice.env.sustainLevel = 0;
        voice.env.releaseRate = 0;
        voice.env.targetAttackRate = 0;
        voice.env.targetDecayRate = 0;
        voice.env.targetSustainLevel = 0;
        voice.env.targetReleaseRate = 0;
        voice.oscOutput = 0;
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
    pendingResamplerClear.store(false, std::memory_order_relaxed);
    pendingDormantCheck.store(false, std::memory_order_relaxed);
    pendingModelSync.store(false, std::memory_order_relaxed);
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
    pendingModelSync.store(true, std::memory_order_release);
    isDormant.store(false, std::memory_order_release);
}

SIDModel SID::GetModel() const {
    return model.load(std::memory_order_relaxed);
}

void SID::EnableSound(bool enable) {
    std::lock_guard<std::mutex> lock(sidMutex);

    const bool wasEnabled = soundEnabled.load(std::memory_order_relaxed);
    if (!wasEnabled && enable) {
        pendingResamplerClear.store(true, std::memory_order_release);
        filter.filterCoefficientsDirty = true;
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
        pendingResamplerClear.store(true, std::memory_order_release);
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
        Oscillator& osc = *(voices.data() + voiceIdx);

        osc.frequency = static_cast<uint32_t>(regs[regOffset]) | (static_cast<uint32_t>(regs[regOffset + 1]) << 8);
        osc.pulseWidth = static_cast<uint16_t>(regs[regOffset + 2]) |
                         (static_cast<uint16_t>(regs[regOffset + 3] & 0x0F) << 8);
        osc.control = regs[regOffset + 4];

        const uint8_t attackDecay = regs[regOffset + 5];
        const uint8_t sustainRelease = regs[regOffset + 6];
        osc.env.targetAttackRate = (attackDecay >> 4) & 0xF;
        osc.env.targetDecayRate = attackDecay & 0xF;
        osc.env.targetSustainLevel = (sustainRelease >> 4) & 0xF;
        osc.env.targetReleaseRate = sustainRelease & 0xF;
        if (reg == regOffset + 5 || reg == regOffset + 6) {
            if (regs[regOffset + 5] == 0 && regs[regOffset + 6] == 0 && (osc.control & 0x01) == 0) {
                adsrBugMonitors[voiceIdx].MarkHardRestart();
            }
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
            filter.filterCoefficientsDirty = true;
        }
    } else if (reg == 0x15 || reg == 0x16) {
        filter.filterCoefficientsDirty = true;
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
    if (!uiWriteQueue.empty()) [[unlikely]] {
        ProcessPendingUIWrites();
    }
    audioSink.FlushAvailableOutput(resampler, emulationPaused.load(std::memory_order_relaxed),
                                   soundEnabled.load(std::memory_order_relaxed));
}

template <bool Profiled, SIDModel Model>
void SID::ClockModel() {
    clockCounter++;

    std::chrono::steady_clock::time_point oscStart;
    if constexpr (Profiled) {
        oscStart = std::chrono::steady_clock::now();
    }
    Oscillator* const v = voices.data();
    v[0].Next<Model>(v[2]);
    v[1].Next<Model>(v[0]);
    v[2].Next<Model>(v[1]);
    if constexpr (Profiled) {
        profilingStats.oscillatorNanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - oscStart)
                .count());
    }

    std::chrono::steady_clock::time_point envStart;
    if constexpr (Profiled) {
        envStart = std::chrono::steady_clock::now();
    }
    for (std::size_t i = 0; i < 3; ++i) {
        const bool newGate = (v[i].control & 0x01) != 0;
        const bool oldGate = v[i].env.gate;
        if (oldGate != newGate) [[unlikely]] {
            if (oldGate) {
                const bool hardRestart = (v[i].env.targetAttackRate == 0 && v[i].env.targetDecayRate == 0 &&
                                          v[i].env.targetSustainLevel == 0 && v[i].env.targetReleaseRate == 0);
                adsrBugMonitors[i].OnGateOff(clockCounter, hardRestart);
            } else {
                const uint64_t twoFrames = twoFramesClocks.load(std::memory_order_relaxed);
                const bool isAttackZero =
                    (v[i].env.rateCounter > RATE_COUNTER_PERIODS[v[i].env.targetAttackRate & 0x0F]);
                adsrBugMonitors[i].OnGateOn(clockCounter, twoFrames, isAttackZero);
            }
        }
        v[i].env.Update(newGate);
    }
    if constexpr (Profiled) {
        profilingStats.envelopeNanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - envStart)
                .count());
        ++profilingStats.clockCount;
    }

    voice3OscOutput = static_cast<uint8_t>((v[2].oscOutput >> 4) & 0xFF);
    voice3EnvOutput = v[2].env.level;

    const uint16_t envOr = v[0].env.level | v[1].env.level | v[2].env.level;

    if (!soundEnabled.load(std::memory_order_relaxed)) {
        if (envOr == 0) {
            filter.Reset();
            filter.UpdateVolumeAndMode(registers[0x18], Model);
            UpdateDormantState();
        }
        return;
    }

    std::chrono::steady_clock::time_point filterStart;
    if constexpr (Profiled) {
        filterStart = std::chrono::steady_clock::now();
    }

    if (filter.filterCoefficientsDirty) [[unlikely]] {
        UpdateFilterCoefficients();
    }

    const uint8_t currentVolume = volumeRegister & 0x0F;
    if (envOr == 0 && (Model != SIDModel::MOS6581 || currentVolume == 0) &&
        filter.IsSilent()) [[likely]] {
        if constexpr (Profiled) {
            profilingStats.filterNanoseconds += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - filterStart)
                    .count());
            const auto resamplerStart = std::chrono::steady_clock::now();
            resampler.PushSample(0.0);
            profilingStats.resamplerNanoseconds += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - resamplerStart)
                    .count());
            const auto outputStart = std::chrono::steady_clock::now();
            if (resampler.HasOutput()) [[unlikely]] {
                FlushAvailableOutput();
            }
            profilingStats.outputNanoseconds += static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - outputStart)
                    .count());
        } else {
            resampler.PushSample(0.0);
            if (resampler.HasOutput()) [[unlikely]] {
                FlushAvailableOutput();
            }
        }
        return;
    }

    int32_t filteredInt = 0;
    int32_t directInt = 0;
    const uint8_t voiceMask = effectiveVoiceMask.load(std::memory_order_relaxed);
    const uint8_t filtMask = filterFiltMask;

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
        } else if ((filterMode & 0x80U) == 0U) {
            directInt += sample;
        }
    }

    static constexpr float INV_VOICE_SCALE = 1.0F / (2048.0F * 255.0F);
    const float filteredInput = static_cast<float>(filteredInt) * INV_VOICE_SCALE;
    const float directOutput = static_cast<float>(directInt) * INV_VOICE_SCALE;

    const double filteredMix = filter.Process<Model>(filteredInput, directOutput, envOr == 0);
    if (std::abs(filteredMix) < 1e-15 && envOr == 0) {
        UpdateDormantState();
    }

    if constexpr (Profiled) {
        profilingStats.filterNanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - filterStart)
                .count());

        const auto resamplerStart = std::chrono::steady_clock::now();
        resampler.PushSample(filteredMix);
        profilingStats.resamplerNanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - resamplerStart)
                .count());

        const auto outputStart = std::chrono::steady_clock::now();
        if (resampler.HasOutput()) [[unlikely]] {
            FlushAvailableOutput();
        }
        profilingStats.outputNanoseconds += static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - outputStart)
                .count());
    } else {
        resampler.PushSample(filteredMix);
        if (resampler.HasOutput()) [[unlikely]] {
            FlushAvailableOutput();
        }
    }
}

template <bool Profiled>
void SID::ClockInternal() {
    if (model.load(std::memory_order_relaxed) == SIDModel::MOS6581) {
        ClockModel<Profiled, SIDModel::MOS6581>();
    } else {
        ClockModel<Profiled, SIDModel::MOS8580>();
    }
}

void SID::ClockProfiled() {
    ClockInternal<true>();
}

void SID::ClockSlow() {
    if (!uiWriteQueue.empty()) [[unlikely]] {
        ProcessPendingUIWrites();
    }
    if (pendingResamplerClear.load(std::memory_order_acquire)) [[unlikely]] {
        pendingResamplerClear.store(false, std::memory_order_release);
        resampler.Clear();
        filter.dcBlockerState = 0.0;
        filter.dcBlockerPrevIn = 0.0;
        audioSink.ClearSampleBuffer();
    }
    if (pendingModelSync.load(std::memory_order_acquire)) [[unlikely]] {
        pendingModelSync.store(false, std::memory_order_release);
        const SIDModel activeModel = model.load(std::memory_order_relaxed);
        filter.UpdateVolumeAndMode(registers[0x18], activeModel);
        filter.filterCoefficientsDirty = true;
        UpdateDormantState();
    }
    if (pendingDormantCheck.load(std::memory_order_acquire)) [[unlikely]] {
        pendingDormantCheck.store(false, std::memory_order_release);
        UpdateDormantState();
    }

    if (clockCounter >= nextTrackerFrameClock) [[unlikely]] {
        const uint64_t period = trackerFramePeriod.load(std::memory_order_relaxed);
        nextTrackerFrameClock = clockCounter + (period > 0ULL ? period : 16666ULL);
        trackerLogger.CommitFrame();
    }

    if (profilingEnabled.load(std::memory_order_relaxed)) [[unlikely]] {
        ClockProfiled();
        return;
    }
    ClockInternal<false>();
}

bool SID::SaveState(std::ostream& out) const {
    std::lock_guard<std::mutex> lock(sidMutex);
    const_cast<SID*>(this)->SyncDormantEnvelopes();
    ISerializable::Serialize(out, registers);
    for (const auto& voice : voices) {
        voice.SaveState(out);
    }
    ISerializable::Serialize(out, volumeRegister);
    const bool snd = soundEnabled.load(std::memory_order_relaxed);
    const bool paused = emulationPaused.load(std::memory_order_relaxed);
    ISerializable::Serialize(out, snd);
    ISerializable::Serialize(out, paused);
    const double tmpLow = static_cast<double>(filter.filterLow);
    const double tmpBand = static_cast<double>(filter.filterBand);
    ISerializable::Serialize(out, tmpLow);
    ISerializable::Serialize(out, tmpBand);
    ISerializable::Serialize(out, filter.dcBlockerState);
    ISerializable::Serialize(out, filter.dcBlockerPrevIn);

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
    double tmpLow = 0.0;
    double tmpBand = 0.0;
    ISerializable::Deserialize(inStream, tmpLow);
    ISerializable::Deserialize(inStream, tmpBand);
    filter.filterLow = static_cast<float>(tmpLow);
    filter.filterBand = static_cast<float>(tmpBand);
    ISerializable::Deserialize(inStream, filter.dcBlockerState);
    ISerializable::Deserialize(inStream, filter.dcBlockerPrevIn);
    filter.filterCoefficientsDirty = true;

    uint8_t mod = 0;
    if (!inStream.eof()) {
        ISerializable::Deserialize(inStream, mod);
        model.store(static_cast<SIDModel>(mod), std::memory_order_relaxed);
    }
    filterFiltMask = registers[0x17] & 0x0F;
    filterMode = registers[0x18] & 0xF0;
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
    pendingDormantCheck.store(true, std::memory_order_release);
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
    pendingDormantCheck.store(true, std::memory_order_release);
}

void SID::SetProfilingEnabled(bool enabled) {
    profilingEnabled.store(enabled, std::memory_order_relaxed);
    if (enabled) {
        isDormant.store(false, std::memory_order_release);
    } else {
        pendingDormantCheck.store(true, std::memory_order_release);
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
