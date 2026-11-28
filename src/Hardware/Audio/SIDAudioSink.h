#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>

#ifndef TARGET_WASM
#include "Hardware/Audio/AudioRecorder.h"
#endif
#include "Hardware/Audio/SIDResampler.h"

namespace Hardware {

class SIDAudioSink {
   public:
    static constexpr size_t AUDIO_SNAPSHOT_SIZE = 256;

    SIDAudioSink();
    ~SIDAudioSink();

    SIDAudioSink(const SIDAudioSink&) = delete;
    SIDAudioSink& operator=(const SIDAudioSink&) = delete;
    SIDAudioSink(SIDAudioSink&&) = delete;
    SIDAudioSink& operator=(SIDAudioSink&&) = delete;

    void Init(int sampleRate = 48000);
    void Close();
    void Reset();

    void FlushAvailableOutput(SIDResampler& resampler, bool emulationPaused, bool soundEnabled);

    void StartRecording(const std::string& filename, bool emulationPaused, bool soundEnabled);
    void StopRecording();
    [[nodiscard]] bool IsRecording() const;

    void SetAudioCallback(std::function<void(const int16_t*, int)> callback);
    void ClearAudioCallback();
    [[nodiscard]] bool HasAudioCallback() const;

    void GetAudioSnapshot(std::span<float> outBuffer) const;

    void UpdateAudioState(bool soundEnabled, bool emulationPaused);
    void ClearAudioStream();
    void ClearSampleBuffer() noexcept { sampleCount = 0; }
    void OnResumePlayback(bool soundEnabled);

    [[nodiscard]] int GetSampleRate() const { return sampleRate; }

   private:
    static constexpr size_t SAMPLE_BUFFER_CAPACITY = 512;

    SDL_AudioStream* audioStream = nullptr;
    int sampleRate = 48000;

    std::array<int16_t, SAMPLE_BUFFER_CAPACITY> sampleBuffer{};
    uint16_t sampleCount = 0;

    mutable std::mutex sinkControlMutex;
#ifndef TARGET_WASM
    std::unique_ptr<AudioRecorder> recorder;
#endif
    std::string pendingFilename;
    std::function<void(const int16_t*, int)> audioCallback;
    std::atomic<bool> hasRecorderFlag{false};
    std::atomic<bool> isRecordingFlag{false};
    std::atomic<bool> hasAudioCallbackFlag{false};

    alignas(64) std::atomic<uint32_t> visualizerSeq{0};
    mutable std::array<std::atomic<float>, AUDIO_SNAPSHOT_SIZE> visualizerBuffer{};
    std::atomic<size_t> visualizerWriteIndex{0};
};

}  // namespace Hardware
