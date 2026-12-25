#include "Hardware/Audio/AudioRecorder.h"

namespace Hardware {

AudioRecorder::AudioRecorder() = default;

AudioRecorder::~AudioRecorder() = default;

bool AudioRecorder::Start(const std::string& /*filename*/, int /*sampleRate*/) {
    return false;
}

void AudioRecorder::Stop() {}

void AudioRecorder::PushAudio(std::span<const int16_t> /*samples*/) {}

void AudioRecorder::WorkerThread() {}

}  // namespace Hardware
