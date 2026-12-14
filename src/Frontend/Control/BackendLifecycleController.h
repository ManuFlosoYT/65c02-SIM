#pragma once

#include <cstdint>
#include <string_view>

#include "Frontend/Control/EmulationState.h"

namespace Control {

struct AppState;
class RecordingController;

class BackendLifecycleController {
public:
    explicit BackendLifecycleController(AppState& state, RecordingController* recording = nullptr) noexcept;

    void SetRecordingController(RecordingController* recording) noexcept { recording_ = recording; }

    bool CreateBackend(int sidSampleRate = kDefaultSidSampleRate);
    void DestroyBackend();
    bool RecreateBackend(int sidSampleRate = kDefaultSidSampleRate);
    void TriggerBackendError(std::string_view summary, bool fatal = true);
    void ConnectBackendCallbacksAndConfig();
    void TickBackendSync(uint64_t nowMs);

private:
    AppState& state_;
    RecordingController* recording_ = nullptr;
};

}  // namespace Control
