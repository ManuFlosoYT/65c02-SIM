#pragma once

#include <functional>
#include <memory>

#include "Frontend/Control/EmulationState.h"

class MediaExporter;

namespace Control {

struct AppState;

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

    static void NormalizeSettings(RecordingSettings& settings, bool ffmpegAvailable) noexcept;

    void Update(AppState& state, const std::function<void()>& captureSidWindow);
    void StopAndDetach(AppState& state);

    [[nodiscard]] bool IsActive() const noexcept;

private:
    bool InitializeExporter(AppState& state);

    std::unique_ptr<MediaExporter> exporter_;
};

}  // namespace Control
