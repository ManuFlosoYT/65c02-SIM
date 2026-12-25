#include "Frontend/Control/RecordingController.h"

#include <cmath>
#include <span>

#include "Frontend/Control/AppState.h"
#include "Frontend/MediaExporter.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace Control {

RecordingController::RecordingController() = default;
RecordingController::~RecordingController() = default;

bool RecordingController::IsFFmpegAvailable() noexcept {
    return MediaExporter::IsAvailable();
}

void RecordingController::NormalizeSettings(RecordingSettings& settings, bool ffmpegAvailable) noexcept {
    if (!ffmpegAvailable) {
        settings.type = RecordingType::Audio;
        settings.audioFormat = AudioFormat::WAV;
        return;
    }
    if (settings.type == RecordingType::SIDWindow) {
        settings.recordRaw = false;
        settings.recordProcessed = true;
    } else if (settings.type == RecordingType::Video && settings.recordRaw && settings.recordProcessed) {
        settings.format = VideoFormat::MKV;
    }
}

bool RecordingController::IsActive() const noexcept {
    return exporter_ != nullptr;
}

bool RecordingController::StartAudioRecording(Backend::IEmulatorBackend* backend, const std::string& path) {
    if (backend == nullptr) {
        return false;
    }
    backend->GetSID().StartRecording(path);
    return backend->GetSID().IsRecording();
}

void RecordingController::StartMediaRecording(EmulationState& emulation, const std::string& path) {
    emulation.recordingVideoPath = path;
    emulation.isRecordingVideo = true;
}

bool RecordingController::InitializeExporter(AppState& state, const VideoFrameSource& video) {
    if (!state.backend) {
        return false;
    }
    auto& sid = state.backend->GetSID();

    Frontend::Platform::EnsureVideoEncoderDependencies();

    exporter_ = std::make_unique<MediaExporter>();

    int videoW = kSidCaptureWidth;
    int videoH = kSidCaptureHeight;
    int procW = kSidCaptureWidth;
    int procH = kSidCaptureHeight;

    if (state.emulation.recordingSettings.type != RecordingType::SIDWindow) {
        videoW = Hardware::GPU::VRAM_WIDTH;
        videoH = Hardware::GPU::VRAM_HEIGHT;
        procW = video.processedWidth > 0 ? video.processedWidth : 600;
        procH = video.processedHeight > 0 ? video.processedHeight : 450;
    }

    const MediaExportConfig config{
        .filename = state.emulation.recordingVideoPath,
        .rawWidth = videoW,
        .rawHeight = videoH,
        .processedWidth = procW,
        .processedHeight = procH,
        .sampleRate = state.cachedSidSampleRate,
        .channels = 1,
        .bitDepth = 16,
        .type = state.emulation.recordingSettings.type,
        .format = state.emulation.recordingSettings.format,
        .audioFormat = state.emulation.recordingSettings.audioFormat,
        .recordRaw = state.emulation.recordingSettings.recordRaw,
        .recordProcessed = state.emulation.recordingSettings.recordProcessed,
    };

    if (!exporter_->Initialize(config)) {
        state.emulation.isRecordingVideo = false;
        exporter_.reset();
        return false;
    }

    captureStartTime_ = std::chrono::steady_clock::now();
    totalPausedDuration_ = std::chrono::steady_clock::duration::zero();
    wasPaused_ = false;
    lastCapturePts_ = -1;

    sid.SetAudioCallback([mPtr = exporter_.get()](const int16_t* samples, int count) {
        if (count > 0) {
            mPtr->PushAudio(std::span<const int16_t>(samples, static_cast<std::size_t>(count)));
        }
    });
    return true;
}

void RecordingController::StopAndDetach(AppState& state) {
    state.emulation.isRecordingVideo = false;
    if (state.backend) {
        state.backend->GetSID().ClearAudioCallback();
        if (state.backend->GetSID().IsRecording()) {
            state.backend->GetSID().StopRecording();
        }
    }
    if (exporter_) {
        exporter_->Finalize();
        exporter_.reset();
    }
}

void RecordingController::Update(AppState& state,
                                 const VideoFrameSource& video,
                                 const std::function<void()>& captureSidWindow) {
    if (state.emulation.isRecordingVideo) {
        const bool shouldAutoStop = !state.backend || state.backend->IsHalted() || !state.backend->IsRunning();
        if (shouldAutoStop && (!state.backend || state.backend->GetTotalCycles() > 0)) {
            state.emulation.isRecordingVideo = false;
            if (state.backend && state.backend->GetSID().IsRecording()) {
                state.backend->GetSID().StopRecording();
            }
        }
    }

    if (state.emulation.isRecordingVideo && !exporter_) {
        InitializeExporter(state, video);
    } else if (!state.emulation.isRecordingVideo && exporter_) {
        if (state.backend) {
            state.backend->GetSID().ClearAudioCallback();
        }
        exporter_->Finalize();
        exporter_.reset();
    }

    if (exporter_ && state.emulation.recordingSettings.type != RecordingType::Audio) {
        const bool paused = !state.backend || state.backend->IsPaused();
        uint32_t processedTex = video.processedTextureId != 0 ? video.processedTextureId : video.rawTextureId;
        uint32_t rawTex = video.rawTextureId;

        if (state.emulation.recordingSettings.type == RecordingType::SIDWindow) {
            const auto now = std::chrono::steady_clock::now();
            if (paused) {
                if (!wasPaused_) {
                    lastPauseStart_ = now;
                    wasPaused_ = true;
                }
                return;
            }
            if (wasPaused_) {
                totalPausedDuration_ += (now - lastPauseStart_);
                wasPaused_ = false;
            }
            const auto elapsed = now - captureStartTime_ - totalPausedDuration_;
            const int64_t targetPts = static_cast<int64_t>(
                std::round(std::chrono::duration<double>(elapsed).count() * 60.0));
            if (targetPts <= lastCapturePts_) {
                return;
            }
            if (captureSidWindow) {
                captureSidWindow();
            }
            lastCapturePts_ = targetPts;
            rawTex = video.sidTextureId;
            processedTex = video.sidTextureId;
        }

        exporter_->PushFrames(rawTex, processedTex, paused);
    }
}

}  // namespace Control
