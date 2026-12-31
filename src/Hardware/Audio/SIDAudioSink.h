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

#include "Hardware/Audio/AudioRecorder.h"
#include "Hardware/Audio/SIDResampler.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/Seqlock.h"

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

    void Init(int sampleRate = SidConstants::kDefaultSampleRate);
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
    void ClearSampleBuffer() noexcept {
        sampleCount = 0;
        visualizerStagingCount = 0;
    }
    void OnResumePlayback(bool soundEnabled);

   private:
    static constexpr size_t SAMPLE_BUFFER_CAPACITY = 512;
    static constexpr size_t VISUALIZER_STAGING_CAPACITY = 64;

    void ReplaceRecorder(const std::string& filename);
    void FlushVisualizerStaging() noexcept;

    SDL_AudioStream* audioStream = nullptr;
    int sampleRate = SidConstants::kDefaultSampleRate;

    std::array<int16_t, SAMPLE_BUFFER_CAPACITY> sampleBuffer{};
    uint16_t sampleCount = 0;
    std::array<float, VISUALIZER_STAGING_CAPACITY> visualizerStaging{};
    uint8_t visualizerStagingCount = 0;

    mutable std::mutex sinkControlMutex;
    std::unique_ptr<AudioRecorder> recorder;
    std::string pendingFilename;
    std::function<void(const int16_t*, int)> audioCallback;
    std::atomic<bool> hasRecorderFlag{false};
    std::atomic<bool> isRecordingFlag{false};
    std::atomic<bool> hasAudioCallbackFlag{false};

    Seqlock visualizerLock;
    mutable std::array<std::atomic<float>, AUDIO_SNAPSHOT_SIZE> visualizerBuffer{};
    std::atomic<size_t> visualizerWriteIndex{0};
};

}  // namespace Hardware
