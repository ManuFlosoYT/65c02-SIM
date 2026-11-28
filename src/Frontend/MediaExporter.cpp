#ifndef TARGET_WASM
#include "Frontend/MediaExporter.h"
#include <algorithm>
#include <cmath>
#include <span>

MediaExporter::MediaExporter() = default;

MediaExporter::~MediaExporter() {
    Finalize();
}

bool MediaExporter::Initialize(const std::string& filename,
                                int rawW, int rawH,
                                int processedW, int processedH,
                                const AudioParams& audioParams,
                                Control::RecordingType type,
                                Control::VideoFormat format,
                                Control::AudioFormat audioFormat,
                                bool recordRaw,
                                bool recordProcessed) {
    encoder = std::make_unique<FFmpegEncoder>();
    if (!encoder->Initialize(filename, rawW, rawH, processedW, processedH,
                             audioParams, type, format, audioFormat,
                             recordRaw, recordProcessed)) {
        encoder.reset();
        return false;
    }

    if (type == Control::RecordingType::Audio) {
        grabber.Initialize(rawW, rawH, processedW, processedH, false, false);
    } else {
        grabber.Initialize(rawW, rawH, processedW, processedH, recordRaw, recordProcessed);
    }

    videoQueue.clear();
    videoFreeQueue.clear();
    audioQueue.clear();
    stagingVideoFrame = {};
    wakeUpCount.store(0, std::memory_order_relaxed);
    startTime = std::chrono::steady_clock::now();
    totalPausedDuration = std::chrono::steady_clock::duration::zero();
    wasPaused = false;
    lastRecordedPts = -1;
    isRunning = true;
    workerThread = std::thread(&MediaExporter::WorkerLoop, this);
    return true;
}

void MediaExporter::PushFrames(uint32_t texRaw, uint32_t texProcessed, bool emulationPaused) {
    if (!isRunning) {
        return;
    }

    auto now = std::chrono::steady_clock::now();
    if (emulationPaused) {
        if (!wasPaused) {
            lastPauseStart = now;
            wasPaused = true;
        }
        return;
    }

    if (wasPaused) {
        totalPausedDuration += (now - lastPauseStart);
        wasPaused = false;
    }

    auto elapsed = now - startTime - totalPausedDuration;
    int64_t targetPts = static_cast<int64_t>(std::round(std::chrono::duration<double>(elapsed).count() * 60.0));
    if (targetPts <= lastRecordedPts) {
        return;
    }

    if (stagingVideoFrame.rawPixels.empty() && stagingVideoFrame.processedPixels.empty()) {
        (void)videoFreeQueue.pop(stagingVideoFrame);
    }
    if (grabber.Capture(texRaw, texProcessed, stagingVideoFrame)) {
        stagingVideoFrame.pts = targetPts;
        if (videoQueue.push(std::move(stagingVideoFrame))) {
            lastRecordedPts = targetPts;
            wakeUpCount.fetch_add(1, std::memory_order_release);
            wakeUpCount.notify_one();
        }
    }
}

void MediaExporter::PushAudio(std::span<const int16_t> samples) {
    if (!isRunning || samples.empty()) {
        return;
    }
    size_t offset = 0;
    bool pushedAny = false;
    while (offset < samples.size()) {
        AudioChunk chunk;
        const size_t n = std::min<size_t>(samples.size() - offset, chunk.data.size());
        std::copy_n(samples.data() + offset, n, chunk.data.data());
        chunk.count = static_cast<uint16_t>(n);
        if (!audioQueue.push(chunk)) {
            break;
        }
        pushedAny = true;
        offset += n;
    }
    if (pushedAny) {
        wakeUpCount.fetch_add(1, std::memory_order_release);
        wakeUpCount.notify_one();
    }
}

void MediaExporter::WorkerLoop() {
    for (;;) {
        // Snapshot wakeUpCount before checking queues/isRunning to avoid missed-wakeup deadlock.
        const int val = wakeUpCount.load(std::memory_order_acquire);

        bool didWork = false;
        AudioChunk aData;
        while (audioQueue.pop(aData)) {
            didWork = true;
            if (encoder != nullptr && aData.count > 0) {
                encoder->ProcessAudioData(std::span<const int16_t>(aData.data.data(), aData.count));
            }
        }

        VideoFrameData vData;
        if (videoQueue.pop(vData)) {
            didWork = true;
            if (encoder != nullptr) {
                encoder->ProcessVideoFrame(vData);
            }
            (void)videoFreeQueue.push(std::move(vData));
        }

        if (!didWork) {
            if (!isRunning.load(std::memory_order_acquire) && videoQueue.empty() && audioQueue.empty()) {
                break;
            }
            wakeUpCount.wait(val, std::memory_order_acquire);
        }
    }

    if (encoder != nullptr) {
        encoder->Finalize();
    }
}

void MediaExporter::Finalize() {
    if (isRunning) {
        isRunning = false;
        wakeUpCount.fetch_add(1, std::memory_order_release);
        wakeUpCount.notify_all();
        if (workerThread.joinable()) {
            workerThread.join();
        }
    }

    videoQueue.clear();
    videoFreeQueue.clear();
    audioQueue.clear();
    stagingVideoFrame = {};
    grabber.Cleanup();
    encoder.reset();
}
#endif
