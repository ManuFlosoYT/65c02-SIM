#include "Frontend/MediaExporter.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <span>
#include <thread>

#include "Frontend/Control/RecordingClock.h"
#include "Frontend/FFmpegEncoder.h"
#include "Frontend/GLPboFrameGrabber.h"
#include "Hardware/Core/SPSCQueue.h"

struct MediaExporter::Impl {
    struct AudioChunk {
        std::array<int16_t, 512> data{};
        uint16_t count = 0;
    };

    void WorkerLoop() {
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

    GLPboFrameGrabber grabber;
    std::unique_ptr<FFmpegEncoder> encoder;
    std::thread workerThread;

    Hardware::SPSCQueue<VideoFrameData, 16> videoQueue;
    Hardware::SPSCQueue<VideoFrameData, 16> videoFreeQueue;
    Hardware::SPSCQueue<AudioChunk, 256> audioQueue;
    VideoFrameData stagingVideoFrame;
    int processedW = 0;
    int processedH = 0;

    std::atomic<int> wakeUpCount{0};
    std::atomic<bool> isRunning{false};

    Control::RecordingClock clock;
};

MediaExporter::MediaExporter() : impl_(std::make_unique<Impl>()) {}

MediaExporter::~MediaExporter() {
    Finalize();
}

bool MediaExporter::IsAvailable() noexcept {
    return FFmpegEncoder::IsAvailable();
}

bool MediaExporter::Initialize(const Control::MediaExportConfig& config) {
    impl_->encoder = std::make_unique<FFmpegEncoder>();
    if (!impl_->encoder->Initialize(config)) {
        impl_->encoder.reset();
        return false;
    }

    impl_->processedW = config.processedWidth;
    impl_->processedH = config.processedHeight;
    if (config.type == Control::RecordingType::Audio) {
        impl_->grabber.Initialize(config.rawWidth, config.rawHeight, config.processedWidth, config.processedHeight,
                                  false, false);
    } else {
        impl_->grabber.Initialize(config.rawWidth, config.rawHeight, config.processedWidth, config.processedHeight,
                                  config.recordRaw, config.recordProcessed);
    }

    impl_->videoQueue.clear();
    impl_->videoFreeQueue.clear();
    impl_->audioQueue.clear();
    impl_->stagingVideoFrame = {};
    impl_->wakeUpCount.store(0, std::memory_order_relaxed);
    impl_->clock.Reset();
    impl_->isRunning = true;
    impl_->workerThread = std::thread(&Impl::WorkerLoop, impl_.get());
    return true;
}

void MediaExporter::PushFrames(uint32_t texRaw, uint32_t texProcessed, bool emulationPaused) {
    if (!impl_->isRunning) {
        return;
    }

    int64_t targetPts = 0;
    if (!impl_->clock.TryNextPts(emulationPaused, targetPts)) {
        return;
    }

    if (impl_->stagingVideoFrame.rawPixels.empty() && impl_->stagingVideoFrame.processedPixels.empty()) {
        (void)impl_->videoFreeQueue.pop(impl_->stagingVideoFrame);
    }
    if (impl_->grabber.Capture(texRaw, texProcessed, impl_->processedW, impl_->processedH, impl_->stagingVideoFrame)) {
        impl_->stagingVideoFrame.pts = targetPts;
        if (impl_->videoQueue.push(std::move(impl_->stagingVideoFrame))) {
            impl_->clock.CommitPts(targetPts);
            impl_->wakeUpCount.fetch_add(1, std::memory_order_release);
            impl_->wakeUpCount.notify_one();
        }
    }
}

void MediaExporter::PushAudio(std::span<const int16_t> samples) {
    if (!impl_->isRunning || samples.empty()) {
        return;
    }
    size_t offset = 0;
    bool pushedAny = false;
    while (offset < samples.size()) {
        Impl::AudioChunk chunk;
        const size_t n = std::min<size_t>(samples.size() - offset, chunk.data.size());
        std::copy_n(samples.data() + offset, n, chunk.data.data());
        chunk.count = static_cast<uint16_t>(n);
        if (!impl_->audioQueue.push(chunk)) {
            break;
        }
        pushedAny = true;
        offset += n;
    }
    if (pushedAny) {
        impl_->wakeUpCount.fetch_add(1, std::memory_order_release);
        impl_->wakeUpCount.notify_one();
    }
}

void MediaExporter::Finalize() {
    if (!impl_) {
        return;
    }
    if (impl_->isRunning) {
        impl_->isRunning = false;
        impl_->wakeUpCount.fetch_add(1, std::memory_order_release);
        impl_->wakeUpCount.notify_all();
        if (impl_->workerThread.joinable()) {
            impl_->workerThread.join();
        }
    }

    impl_->videoQueue.clear();
    impl_->videoFreeQueue.clear();
    impl_->audioQueue.clear();
    impl_->stagingVideoFrame = {};
    impl_->grabber.Cleanup();
    impl_->encoder.reset();
}
