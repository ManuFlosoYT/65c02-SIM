#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "Frontend/Control/EmulationState.h"

class MediaExporter;

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

struct AppState;

struct VideoFrameSource {
    uint32_t rawTextureId = 0;
    uint32_t processedTextureId = 0;
    int processedWidth = 0;
    int processedHeight = 0;
    uint32_t sidTextureId = 0;
};

class RecordingController {
public:
    static constexpr int kSidCaptureWidth = 1280;
    static constexpr int kSidCaptureHeight = 720;

    RecordingController();
    ~RecordingController();

    RecordingController(const RecordingController&) = delete;
    RecordingController& operator=(const RecordingController&) = delete;
    RecordingController(RecordingController&&) = delete;
    RecordingController& operator=(RecordingController&&) = delete;

    [[nodiscard]] static bool IsFFmpegAvailable() noexcept;
    static void NormalizeSettings(RecordingSettings& settings, bool ffmpegAvailable) noexcept;

    bool StartAudioRecording(Backend::IEmulatorBackend* backend, const std::string& path);
    void StartMediaRecording(EmulationState& emulation, const std::string& path);

    void Update(AppState& state,
                const VideoFrameSource& video,
                const std::function<void()>& captureSidWindow);
    void StopAndDetach(AppState& state);

    [[nodiscard]] bool IsActive() const noexcept;

private:
    bool InitializeExporter(AppState& state, const VideoFrameSource& video);

    std::unique_ptr<MediaExporter> exporter_;
    std::chrono::steady_clock::time_point captureStartTime_{};
    std::chrono::steady_clock::duration totalPausedDuration_{0};
    std::chrono::steady_clock::time_point lastPauseStart_{};
    bool wasPaused_ = false;
    int64_t lastCapturePts_ = -1;
};

}  // namespace Control
