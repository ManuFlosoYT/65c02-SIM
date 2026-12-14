#include "Frontend/Control/RecordingController.h"

#include <span>

#include "Frontend/Control/AppState.h"
#include "Frontend/MediaExporter.h"

namespace Control {

RecordingController::RecordingController() = default;
RecordingController::~RecordingController() = default;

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

bool RecordingController::InitializeExporter(AppState& state) {
    if (!state.backend) {
        return false;
    }
    auto& sid = state.backend->GetSID();

    exporter_ = std::make_unique<MediaExporter>();
    const MediaExporter::AudioParams audioParams{
        .sampleRate = state.cachedSidSampleRate,
        .channels = 1,
        .bitDepth = 16,
    };

    int videoW = kSidCaptureWidth;
    int videoH = kSidCaptureHeight;
    int procW = kSidCaptureWidth;
    int procH = kSidCaptureHeight;

    if (state.emulation.recordingSettings.type != RecordingType::SIDWindow) {
        videoW = Hardware::GPU::VRAM_WIDTH;
        videoH = Hardware::GPU::VRAM_HEIGHT;
        procW = state.render.lastDisplayW > 0 ? state.render.lastDisplayW : 600;
        procH = state.render.lastDisplayH > 0 ? state.render.lastDisplayH : 450;
    }

    const bool initOk = exporter_->Initialize(
        state.emulation.recordingVideoPath,
        videoW, videoH, procW, procH, audioParams,
        state.emulation.recordingSettings.type,
        state.emulation.recordingSettings.format,
        state.emulation.recordingSettings.audioFormat,
        state.emulation.recordingSettings.recordRaw,
        state.emulation.recordingSettings.recordProcessed);
    if (!initOk) {
        state.emulation.isRecordingVideo = false;
        exporter_.reset();
        return false;
    }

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

void RecordingController::Update(AppState& state, const std::function<void()>& captureSidWindow) {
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
        InitializeExporter(state);
    } else if (!state.emulation.isRecordingVideo && exporter_) {
        if (state.backend) {
            state.backend->GetSID().ClearAudioCallback();
        }
        exporter_->Finalize();
        exporter_.reset();
    }

    if (exporter_ && state.emulation.recordingSettings.type != RecordingType::Audio) {
        uint32_t processedTex = state.render.lastDisplayTex != 0 ? state.render.lastDisplayTex : state.render.vramTexture;
        uint32_t rawTex = state.render.vramTexture;

        if (state.emulation.recordingSettings.type == RecordingType::SIDWindow) {
            if (captureSidWindow) {
                captureSidWindow();
            }
            rawTex = state.render.sidTexture;
            processedTex = state.render.sidTexture;
        }

        exporter_->PushFrames(rawTex, processedTex, state.backend ? state.backend->IsPaused() : true);
    }
}

}  // namespace Control
