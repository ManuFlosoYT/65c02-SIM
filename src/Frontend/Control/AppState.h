#pragma once

#include <memory>

#include "Backend/BackendError.h"
#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/UIModalState.h"

namespace Control {

struct AppState {
    enum class BackendStatus { Uninitialized, Initializing, Ready, Error };

    std::unique_ptr<Backend::IEmulatorBackend> backend;
    Backend::BackendErrorState lastBackendError;

    ROMState rom;
    ScriptState script;
    EmulationState emulation;
    UpdateState update;
    CRTParams crt;
    RenderState render;
    PopupState popups;
    SDKState sdk;
    IDEState ide;

    BackendStatus backendStatus = BackendStatus::Uninitialized;
    int cachedSidSampleRate = kDefaultSidSampleRate;
    DebuggerState debugger;
    bool requestExit = false;

    [[nodiscard]] bool HasBackend() const noexcept {
        return backend != nullptr && backendStatus == BackendStatus::Ready;
    }
};

}  // namespace Control
