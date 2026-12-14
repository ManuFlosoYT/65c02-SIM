#include "Frontend/Control/BackendLifecycleController.h"

#include <exception>

#include "Backend/BackendFactory.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/Control/RecordingController.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Console.h"
#include "Hardware/Core/Logger.h"

namespace Control {

BackendLifecycleController::BackendLifecycleController(AppState& state, RecordingController* recording) noexcept
    : state_(state), recording_(recording) {}

void BackendLifecycleController::ConnectBackendCallbacksAndConfig() {
    if (!state_.backend) {
        return;
    }
    state_.backend->SetOutputCallback(::Console::OutputCallback);
    ::Console::SetInputResponseCallback([this](char c) {
        if (state_.backend) {
            state_.backend->InjectKey(c);
        }
    });
    state_.backend->SetGPUEnabled(state_.emulation.gpuEnabled);
    state_.backend->SetTargetIPS(state_.emulation.instructionsPerFrame);
    state_.backend->SetCycleAccurate(state_.emulation.cycleAccurate);
    state_.backend->SetAutoReload(state_.emulation.autoReload);
    state_.backend->SetSDEnabled(state_.emulation.sdEnabled);
    state_.backend->SetESPEnabled(state_.emulation.espEnabled);
    state_.backend->SetRasterBeamSlowMotion(state_.crt.rasterBeam);
    state_.backend->GetSID().Init(state_.cachedSidSampleRate);
}

bool BackendLifecycleController::CreateBackend(int sidSampleRate) {
    if (sidSampleRate > 0) {
        state_.cachedSidSampleRate = sidSampleRate;
    }
    try {
        state_.backend = Backend::CreateEmulatorBackend();
        if (!state_.backend) {
            TriggerBackendError("Failed to create backend instance.", true);
            return false;
        }
        ConnectBackendCallbacksAndConfig();
        state_.backendStatus = AppState::BackendStatus::Ready;
        state_.lastBackendError.Clear();
        return true;
    } catch (const std::exception& e) {
        TriggerBackendError(e.what(), true);
        return false;
    } catch (...) {
        TriggerBackendError("Unknown error while creating backend instance.", true);
        return false;
    }
}

void BackendLifecycleController::DestroyBackend() {
    if (recording_ != nullptr) {
        recording_->StopAndDetach(state_);
    }
    if (state_.backend) {
        try {
            state_.backend->Stop();
        } catch (...) {
        }
        state_.backend.reset();
    }
    state_.backendStatus = AppState::BackendStatus::Uninitialized;
}

bool BackendLifecycleController::RecreateBackend(int sidSampleRate) {
    DestroyBackend();
    if (!CreateBackend(sidSampleRate > 0 ? sidSampleRate : state_.cachedSidSampleRate)) {
        return false;
    }
    state_.backendStatus = AppState::BackendStatus::Ready;
    state_.lastBackendError.Clear();
    return true;
}

void BackendLifecycleController::TriggerBackendError(std::string_view summary, bool fatal) {
    Core::Logger::Error("Backend Error: {}", summary);
    const std::string trace = Frontend::Platform::CaptureStackTrace();
    state_.lastBackendError.Set(summary, trace, fatal);
    state_.backendStatus = AppState::BackendStatus::Error;
    if (fatal && state_.backend) {
        try {
            state_.backend->Stop();
        } catch (...) {
        }
    }
}

void BackendLifecycleController::TickBackendSync(uint64_t nowMs) {
    if (state_.backend && state_.backend->HasError()) {
        TriggerBackendError(state_.backend->GetLastError(), true);
        state_.backend->ClearError();
    }

    if (state_.backend && !state_.backend->IsPaused()) {
        state_.emulation.instructionsPerFrame = state_.backend->GetTargetIPS();
    }

    const bool shouldEmitCycles = state_.HasBackend() && !state_.backend->IsPaused() &&
                                  !state_.backend->IsHalted() && !state_.lastBackendError.active;
    state_.popups.UpdateWatchdog(shouldEmitCycles,
                                  state_.backend ? state_.backend->GetTotalCycles() : 0ULL,
                                  nowMs);
}

}  // namespace Control
