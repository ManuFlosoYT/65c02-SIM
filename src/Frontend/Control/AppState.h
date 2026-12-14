#pragma once

#include <memory>
#include <string>

#include "Backend/BackendError.h"
#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/UIModalState.h"
#include "Hardware/Core/MemoryScanner.h"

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
    ScannerState scanner;

    NetworkSnifferState sniffer;
    BackendStatus backendStatus = BackendStatus::Uninitialized;
    int cachedSidSampleRate = 48000;
    DebuggerState debugger;
    bool requestExit = false;

    [[nodiscard]] bool HasBackend() const noexcept {
        return backend != nullptr && backendStatus == BackendStatus::Ready;
    }
};

inline void SyncUIStateFromEmulator(AppState& state) {
    if (!state.backend) {
        return;
    }
    state.rom.loaded = true;
    state.emulation.gpuEnabled = state.backend->IsGPUEnabled();
    state.emulation.instructionsPerFrame = state.backend->GetTargetIPS();
    state.emulation.cycleAccurate = state.backend->IsCycleAccurate();
    state.emulation.autoReload = state.backend->IsAutoReloadEnabled();
    state.emulation.sdLatencyEnabled = state.backend->GetSDCard().IsReadLatencyEnabled();
    state.rom.bin = state.backend->GetCurrentBinPath();
}

}  // namespace Control
