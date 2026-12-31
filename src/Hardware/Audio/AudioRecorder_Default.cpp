#include "Hardware/Audio/AudioRecorder.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/Logger.h"

#include <algorithm>
#include <bit>
#include <span>

namespace Hardware {

namespace {

constexpr std::streamoff kWavChunkSizeOffset = 4;
constexpr std::streamoff kWavDataSizeOffset = 40;
constexpr uint32_t kWavHeaderDataBaseSize = 36U;

#pragma pack(push, 1)
struct WavHeader {
    char riff[4]{'R', 'I', 'F', 'F'};
    uint32_t chunkSize{kWavHeaderDataBaseSize};
    char wave[4]{'W', 'A', 'V', 'E'};
    char fmt[4]{'f', 'm', 't', ' '};
    uint32_t subchunk1Size{16};
    uint16_t audioFormat{1};
    uint16_t numChannels{1};
    uint32_t sampleRate{static_cast<uint32_t>(SidConstants::kDefaultSampleRate)};
    uint32_t byteRate{static_cast<uint32_t>(SidConstants::kDefaultSampleRate) * 2U};
    uint16_t blockAlign{2};
    uint16_t bitsPerSample{16};
    char data[4]{'d', 'a', 't', 'a'};
    uint32_t subchunk2Size{0};
};
#pragma pack(pop)
static_assert(sizeof(WavHeader) == 44);

}  // namespace

AudioRecorder::AudioRecorder() = default;

AudioRecorder::~AudioRecorder() {
    Stop();
}

bool AudioRecorder::Start(const std::string& filename, int sampleRate) {
    if (running) {
        Stop();
    }

    if (outFile.is_open()) {
        outFile.close();
    }

    outFile.open(filename, std::ios::binary);
    if (!outFile.is_open()) {
        Core::Logger::Error("AudioRecorder: Failed to open file {}", filename);
        return false;
    }

    totalDataBytes = 0;
    const uint32_t rate = static_cast<uint32_t>(sampleRate);
    const uint16_t channels = 1;
    const uint16_t bits = 16;
    const uint16_t align = channels * (bits / 8);
    const uint32_t byteRate = rate * align;

    WavHeader header;
    header.sampleRate = rate;
    header.byteRate = byteRate;
    header.blockAlign = align;
    header.bitsPerSample = bits;

    outFile.write(std::bit_cast<const char*>(&header), sizeof(header));
    if (!outFile) {
        outFile.close();
        return false;
    }

    writeIdx.store(0U, std::memory_order_relaxed);
    readIdx.store(0U, std::memory_order_relaxed);
    consumerWaiting.store(false, std::memory_order_relaxed);
    running.store(true, std::memory_order_release);
    worker = std::thread(&AudioRecorder::WorkerThread, this);
    return true;
}

void AudioRecorder::Stop() {
    if (!running.load(std::memory_order_relaxed)) {
        return;
    }

    running.store(false, std::memory_order_release);
    wakeUpCount.fetch_add(1U, std::memory_order_seq_cst);
    wakeUpCount.notify_all();

    if (worker.joinable()) {
        worker.join();
    }

    if (outFile.is_open()) {
        const uint32_t fileSize = totalDataBytes + kWavHeaderDataBaseSize;
        outFile.seekp(kWavChunkSizeOffset);
        outFile.write(std::bit_cast<const char*>(&fileSize), sizeof(fileSize));
        outFile.seekp(kWavDataSizeOffset);
        outFile.write(std::bit_cast<const char*>(&totalDataBytes), sizeof(totalDataBytes));
        outFile.close();
    }

    writeIdx.store(0U, std::memory_order_relaxed);
    readIdx.store(0U, std::memory_order_relaxed);
    consumerWaiting.store(false, std::memory_order_relaxed);
}

void AudioRecorder::PushAudio(std::span<const int16_t> samples) {
    if (!running.load(std::memory_order_acquire) || samples.empty()) {
        return;
    }

    bool pushedAny = false;
    size_t offset = 0;
    while (offset < samples.size()) {
        const size_t w = writeIdx.load(std::memory_order_relaxed);
        const size_t nextW = (w + 1U) & (QUEUE_CAPACITY - 1U);
        if (nextW == readIdx.load(std::memory_order_acquire)) [[unlikely]] {
            break;
        }
        AudioChunk& chunk = audioQueue[w];
        const size_t n = std::min(samples.size() - offset, AudioChunk::CAPACITY);
        std::copy_n(samples.data() + offset, n, chunk.data.data());
        chunk.count = static_cast<uint16_t>(n);
        writeIdx.store(nextW, std::memory_order_release);
        pushedAny = true;
        offset += n;
    }
    if (pushedAny) {
        wakeUpCount.fetch_add(1U, std::memory_order_seq_cst);
        if (consumerWaiting.load(std::memory_order_seq_cst)) {
            wakeUpCount.notify_one();
        }
    }
}

void AudioRecorder::WorkerThread() {
    for (;;) {
        const size_t r = readIdx.load(std::memory_order_relaxed);
        const size_t w = writeIdx.load(std::memory_order_acquire);
        if (r != w) {
            const AudioChunk& chunk = audioQueue[r & (QUEUE_CAPACITY - 1U)];
            if (chunk.count > 0U && outFile.is_open()) {
                const auto bytes = static_cast<std::streamsize>(chunk.count * sizeof(int16_t));
                outFile.write(std::bit_cast<const char*>(chunk.data.data()), bytes);
                totalDataBytes += static_cast<uint32_t>(bytes);
            }
            readIdx.store((r + 1U) & (QUEUE_CAPACITY - 1U), std::memory_order_release);
            continue;
        }
        if (!running.load(std::memory_order_acquire)) {
            break;
        }
        const uint32_t val = wakeUpCount.load(std::memory_order_seq_cst);
        consumerWaiting.store(true, std::memory_order_seq_cst);
        if (readIdx.load(std::memory_order_relaxed) != writeIdx.load(std::memory_order_acquire) ||
            !running.load(std::memory_order_acquire)) {
            consumerWaiting.store(false, std::memory_order_relaxed);
            continue;
        }
        wakeUpCount.wait(val, std::memory_order_acquire);
        consumerWaiting.store(false, std::memory_order_relaxed);
    }
}

}  // namespace Hardware
