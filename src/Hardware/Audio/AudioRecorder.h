#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <string>
#include <thread>

namespace Hardware {

struct alignas(64) AudioChunk {
    static constexpr size_t CAPACITY = 512;
    std::array<int16_t, CAPACITY> data{};
    uint16_t count = 0;
};

class AudioRecorder {
   public:
    AudioRecorder();
    ~AudioRecorder();

    AudioRecorder(const AudioRecorder&) = delete;
    AudioRecorder& operator=(const AudioRecorder&) = delete;

    AudioRecorder(AudioRecorder&&) = delete;
    AudioRecorder& operator=(AudioRecorder&&) = delete;

    bool Start(const std::string& filename, int sampleRate);

    void Stop();

    void PushAudio(std::span<const int16_t> samples);
    void PushAudio(const int16_t* data, size_t numSamples) {
        if (data != nullptr && numSamples > 0) {
            PushAudio(std::span<const int16_t>(data, numSamples));
        }
    }

   private:
    void WorkerThread();

    static constexpr size_t QUEUE_CAPACITY = 128;

    std::ofstream outFile;
    uint32_t totalDataBytes{0};

    alignas(64) std::atomic<size_t> writeIdx{0};
    alignas(64) std::atomic<size_t> readIdx{0};
    std::array<AudioChunk, QUEUE_CAPACITY> audioQueue{};
    std::atomic<uint32_t> wakeUpCount{0};
    std::atomic<bool> consumerWaiting{false};

    std::thread worker;
    std::atomic<bool> running{false};
};

}  // namespace Hardware
