#include "Hardware/Audio/SIDAudioSink.h"
#include "Hardware/Core/Logger.h"

#include <algorithm>
#include <iostream>

namespace Hardware {

SIDAudioSink::SIDAudioSink() = default;

SIDAudioSink::~SIDAudioSink() {
    Close();
}

void SIDAudioSink::Close() {
    if (audioStream != nullptr) {
        SDL_DestroyAudioStream(audioStream);
        audioStream = nullptr;
    }
}

void SIDAudioSink::Init(int sampleRate) {
    this->sampleRate = sampleRate;

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        Core::Logger::Error("SDL Audio init failed: {}", SDL_GetError());
        return;
    }

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = sampleRate;
    want.format = SDL_AUDIO_S16;
    want.channels = 1;

    audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, nullptr, nullptr);
    if (audioStream == nullptr) {
        Core::Logger::Error("Failed to open audio: {}", SDL_GetError());
    } else {
        SDL_ResumeAudioDevice(SDL_GetAudioStreamDevice(audioStream));
    }
}

void SIDAudioSink::Reset() {
    sampleCount = 0;
    const uint32_t seq = visualizerSeq.load(std::memory_order_relaxed);
    visualizerSeq.store(seq + 1U, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (auto& s : visualizerBuffer) {
        s.store(0.0F, std::memory_order_relaxed);
    }
    visualizerWriteIndex.store(0, std::memory_order_relaxed);
    visualizerSeq.store(seq + 2U, std::memory_order_release);
    if (audioStream != nullptr) {
        SDL_ClearAudioStream(audioStream);
    }
}

void SIDAudioSink::ClearAudioStream() {
    if (audioStream != nullptr) {
        SDL_ClearAudioStream(audioStream);
    }
}

void SIDAudioSink::UpdateAudioState(bool soundEnabled, bool emulationPaused) {
    if (audioStream != nullptr) {
        SDL_AudioDeviceID devId = SDL_GetAudioStreamDevice(audioStream);
        if (!soundEnabled || emulationPaused) {
            SDL_PauseAudioDevice(devId);
        } else {
            SDL_ResumeAudioDevice(devId);
        }
    }
}

void SIDAudioSink::OnResumePlayback(bool soundEnabled) {
#ifndef TARGET_WASM
    if (!soundEnabled) {
        return;
    }
    std::string filenameToStart;
    {
        std::lock_guard<std::mutex> lock(sinkControlMutex);
        if (pendingFilename.empty()) {
            return;
        }
        filenameToStart = pendingFilename;
    }
    auto newRecorder = std::make_unique<AudioRecorder>();
    if (newRecorder->Start(filenameToStart, sampleRate)) {
        std::unique_ptr<AudioRecorder> oldRecorder;
        {
            std::lock_guard<std::mutex> lock(sinkControlMutex);
            oldRecorder = std::move(recorder);
            recorder = std::move(newRecorder);
            pendingFilename.clear();
            hasRecorderFlag.store(true, std::memory_order_release);
            isRecordingFlag.store(true, std::memory_order_release);
        }
        if (oldRecorder) {
            oldRecorder->Stop();
        }
    }
#else
    (void)soundEnabled;
#endif
}

void SIDAudioSink::FlushAvailableOutput(SIDResampler& resampler, bool emulationPaused, bool soundEnabled) {
    while (resampler.HasOutput()) {
        const double finalMix = resampler.GetOutput();
        sampleBuffer[sampleCount++] = static_cast<int16_t>(std::clamp(finalMix * 18000.0, -32768.0, 32767.0));

        const uint32_t seq = visualizerSeq.load(std::memory_order_relaxed);
        visualizerSeq.store(seq + 1U, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        const size_t wIdx = visualizerWriteIndex.load(std::memory_order_relaxed);
        visualizerBuffer[wIdx & (AUDIO_SNAPSHOT_SIZE - 1U)].store(static_cast<float>(finalMix), std::memory_order_relaxed);
        visualizerWriteIndex.store(wIdx + 1U, std::memory_order_relaxed);
        visualizerSeq.store(seq + 2U, std::memory_order_release);

        if (sampleCount >= SAMPLE_BUFFER_CAPACITY) {
            if (audioStream != nullptr && !emulationPaused) {
                SDL_PutAudioStreamData(audioStream, sampleBuffer.data(),
                                       static_cast<int>(sampleCount * sizeof(int16_t)));
            }
            if (hasRecorderFlag.load(std::memory_order_acquire) || hasAudioCallbackFlag.load(std::memory_order_acquire)) {
                std::lock_guard<std::mutex> lock(sinkControlMutex);
#ifndef TARGET_WASM
                if (recorder && soundEnabled && !emulationPaused) {
                    recorder->PushAudio(std::span<const int16_t>(sampleBuffer.data(), sampleCount));
                }
#endif
                if (audioCallback) {
                    audioCallback(sampleBuffer.data(), static_cast<int>(sampleCount));
                }
            }
            sampleCount = 0;
        }
    }
}

void SIDAudioSink::StartRecording(const std::string& filename, bool emulationPaused, bool soundEnabled) {
#ifndef TARGET_WASM
    if (!emulationPaused && soundEnabled) {
        auto newRecorder = std::make_unique<AudioRecorder>();
        if (!newRecorder->Start(filename, sampleRate)) {
            return;
        }
        std::unique_ptr<AudioRecorder> oldRecorder;
        {
            std::lock_guard<std::mutex> lock(sinkControlMutex);
            oldRecorder = std::move(recorder);
            recorder = std::move(newRecorder);
            pendingFilename.clear();
            hasRecorderFlag.store(true, std::memory_order_release);
            isRecordingFlag.store(true, std::memory_order_release);
        }
        if (oldRecorder) {
            oldRecorder->Stop();
        }
    } else {
        std::lock_guard<std::mutex> lock(sinkControlMutex);
        pendingFilename = filename;
        isRecordingFlag.store(true, std::memory_order_release);
    }
#else
    (void)filename;
    (void)emulationPaused;
    (void)soundEnabled;
#endif
}

void SIDAudioSink::StopRecording() {
#ifndef TARGET_WASM
    std::unique_ptr<AudioRecorder> oldRecorder;
    {
        std::lock_guard<std::mutex> lock(sinkControlMutex);
        pendingFilename.clear();
        oldRecorder = std::move(recorder);
        hasRecorderFlag.store(false, std::memory_order_release);
        isRecordingFlag.store(false, std::memory_order_release);
    }
    if (oldRecorder) {
        oldRecorder->Stop();
    }
#else
    std::lock_guard<std::mutex> lock(sinkControlMutex);
    pendingFilename.clear();
    isRecordingFlag.store(false, std::memory_order_release);
#endif
}

bool SIDAudioSink::IsRecording() const {
    return isRecordingFlag.load(std::memory_order_acquire);
}

void SIDAudioSink::SetAudioCallback(std::function<void(const int16_t*, int)> callback) {
    std::lock_guard<std::mutex> lock(sinkControlMutex);
    audioCallback = std::move(callback);
    hasAudioCallbackFlag.store(static_cast<bool>(audioCallback), std::memory_order_release);
}

void SIDAudioSink::ClearAudioCallback() {
    std::lock_guard<std::mutex> lock(sinkControlMutex);
    audioCallback = nullptr;
    hasAudioCallbackFlag.store(false, std::memory_order_release);
}

bool SIDAudioSink::HasAudioCallback() const {
    return hasAudioCallbackFlag.load(std::memory_order_acquire);
}

void SIDAudioSink::GetAudioSnapshot(std::span<float> outBuffer) const {
    if (outBuffer.empty()) {
        return;
    }
    const size_t count = std::min(outBuffer.size(), AUDIO_SNAPSHOT_SIZE);
    std::array<float, AUDIO_SNAPSHOT_SIZE> localCopy{};
    for (;;) {
        const uint32_t seq1 = visualizerSeq.load(std::memory_order_acquire);
        if ((seq1 & 1U) != 0U) {
            continue;
        }
        const size_t writeIdx = visualizerWriteIndex.load(std::memory_order_relaxed);
        for (size_t i = 0; i < count; ++i) {
            const size_t bufIdx = (writeIdx + AUDIO_SNAPSHOT_SIZE - count + i) & (AUDIO_SNAPSHOT_SIZE - 1U);
            localCopy[i] = visualizerBuffer[bufIdx].load(std::memory_order_relaxed);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint32_t seq2 = visualizerSeq.load(std::memory_order_relaxed);
        if (seq1 == seq2) {
            break;
        }
    }
    std::copy_n(localCopy.data(), count, outBuffer.data());
    for (size_t i = count; i < outBuffer.size(); ++i) {
        outBuffer[i] = 0.0F;
    }
}

}  // namespace Hardware
