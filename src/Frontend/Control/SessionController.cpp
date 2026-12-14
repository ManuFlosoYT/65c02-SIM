#include "Frontend/Control/SessionController.h"

#include <exception>
#include <filesystem>
#include <fstream>
#include <vector>

#include "Backend/BackendFactory.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/Control/CartridgeUtils.h"
#include "Frontend/Control/RecordingController.h"
#include "Frontend/Control/RomCartridgeLoaderService.h"
#include "Frontend/Control/SDUtils.h"
#include "Frontend/Control/SymbolLoaderService.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/CartridgeLoader.h"
#include "Hardware/Core/Console.h"
#include "Hardware/Core/Logger.h"

namespace Control {

SessionController::SessionController(AppState& state, RecordingController* recording) noexcept
    : state_(state), recording_(recording) {}

void SessionController::ConnectBackendCallbacksAndConfig() {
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

bool SessionController::CreateBackend(int sidSampleRate) {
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

void SessionController::DestroyBackend() {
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

bool SessionController::RecreateBackend(int sidSampleRate, bool reloadRom) {
    DestroyBackend();
    if (!CreateBackend(sidSampleRate > 0 ? sidSampleRate : state_.cachedSidSampleRate)) {
        return false;
    }
    if (reloadRom && (!state_.rom.bin.empty() || !state_.rom.data.empty())) {
        if (LoadRomOrCartridge(state_.rom.bin, state_.rom.data, false, false)) {
            state_.backend->Start();
        } else {
            return false;
        }
    } else {
        state_.backend->Start();
    }
    state_.backendStatus = AppState::BackendStatus::Ready;
    state_.lastBackendError.Clear();
    return true;
}

void SessionController::TriggerBackendError(std::string_view summary, bool fatal) {
    Core::Logger::Error("Backend Error: {}", summary);
    std::string trace = Frontend::Platform::CaptureStackTrace();
    state_.lastBackendError.Set(summary, trace, fatal);
    state_.backendStatus = AppState::BackendStatus::Error;
    if (fatal && state_.backend) {
        try {
            state_.backend->Stop();
        } catch (...) {
        }
    }
}

void SessionController::EnsureBackendStartedWithInitialRom() {
    if (state_.backendStatus != AppState::BackendStatus::Uninitialized) {
        return;
    }
    state_.backendStatus = AppState::BackendStatus::Initializing;
    if (!CreateBackend(state_.cachedSidSampleRate)) {
        return;
    }
    if (!state_.rom.bin.empty() || !state_.rom.data.empty()) {
        if (LoadRomOrCartridge(state_.rom.bin, state_.rom.data, false, false)) {
            state_.backend->Start();
        }
    } else {
        state_.backend->Start();
    }
}

bool SessionController::LoadRomOrCartridge(const std::string& path,
                                             const std::vector<uint8_t>& data,
                                             bool showLoadedPopup,
                                             bool showErrorPopup) {
    const bool isCartridge = path.ends_with(".65c") || path.ends_with(".c65");
    const bool success = isCartridge
        ? Control::LoadCartridge(*this, path, data)
        : Control::LoadBinaryRom(*this, path, data);

    if (success) {
        if (isCartridge && showLoadedPopup) {
            state_.popups.showCartridgeLoaded = true;
        }
        return true;
    }
    if (showErrorPopup) {
        state_.popups.showErrorLoadingRom = true;
    }
    return false;
}

bool SessionController::LoadSavestateFromMemory(std::span<const uint8_t> bytes, std::string_view virtualPath) {
    if (bytes.empty()) {
        return false;
    }
    if (!state_.backend && !CreateBackend(state_.cachedSidSampleRate)) {
        return false;
    }
    std::string pathStr(virtualPath);
    std::ofstream ofs(pathStr, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    ofs.close();
    if (!ofs) {
        return false;
    }
    state_.backend->Pause();
    if (state_.backend->LoadState(pathStr, true)) {
        Control::SyncUIStateFromEmulator(state_);
        state_.backend->Resume();
        return true;
    }
    return false;
}

void SessionController::ExecuteReset() {
    state_.popups.ResetWatchdog();
    const bool wasRunning = state_.backend && !state_.backend->IsPaused();

    if (state_.backend && state_.backend->GetCartridge().loaded &&
        !state_.backend->GetCartridge().sdCardPath.empty() &&
        state_.backend->GetSDCard().IsMounted() && state_.backend->GetSDCard().IsModified()) {
        Core::CartridgeLoader::SaveSDToZip(state_.backend->GetCartridge());
        state_.backend->GetSDCard().SetModified(false);
    }

    static const Core::Cartridge emptyCart;
    Core::Cartridge cart = state_.backend ? state_.backend->GetCartridge() : emptyCart;
    const bool hadCartridge = cart.loaded;
    const std::string romBin = state_.rom.bin;
    const std::vector<uint8_t> romData = state_.rom.data;
    const bool hadRom = state_.rom.loaded;

    RecreateBackend(state_.cachedSidSampleRate, false);

    ::Console::Clear();
    state_.render.crtNeedsReset = true;
    state_.render.lastDisplayTex = 0;

    SymbolLoaderService::SyncToBackend(state_);

    if (hadCartridge) {
        if (Frontend::Platform::SupportsLocalFilesystem() && !cart.sourceZipPath.empty()) {
            std::error_code ec;
            if (std::filesystem::exists(cart.sourceZipPath, ec)) {
                std::string errorMsg;
                Core::Cartridge freshCart;
                if (Core::CartridgeLoader::Load(cart.sourceZipPath, freshCart, errorMsg)) {
                    cart = std::move(freshCart);
                }
            }
        }
        Control::ApplyCartridgeConfig(state_, cart);
        std::string errorMsg;
        if (state_.backend) {
            state_.backend->InitFromMemory(cart.romData, cart.romFileName, errorMsg);
        }
    } else if (hadRom) {
        std::string errorMsg;
        bool initSuccess = false;
        if (!romData.empty() && state_.backend) {
            initSuccess = state_.backend->InitFromMemory(romData, romBin, errorMsg);
        } else if (!romBin.empty() && state_.backend && Frontend::Platform::SupportsLocalFilesystem()) {
            initSuccess = state_.backend->Init(romBin, errorMsg);
        }
        if (!initSuccess) {
            state_.rom.loaded = false;
        }
    }

    if (state_.backend) {
        state_.backend->Start();
        if (wasRunning) {
            state_.backend->Resume();
            state_.backend->GetSID().SetEmulationPaused(false);
        }
    }
}

void SessionController::ExecuteEjectCartridge() {
    if (state_.backend) {
        state_.backend->GetSDCard().Unmount();
        state_.backend->ClearCartridge();
        state_.backend->SetGPUEnabled(false);
        state_.backend->SetESPEnabled(false);
        state_.backend->SetSDEnabled(false);
        state_.backend->SetCycleAccurate(true);
        state_.backend->SetTargetIPS(1000000);
        state_.backend->Reset();
        state_.backend->Pause();
    }
    state_.emulation.gpuEnabled = false;
    state_.emulation.espEnabled = false;
    state_.emulation.sdEnabled = false;
    state_.emulation.cycleAccurate = true;
    state_.emulation.instructionsPerFrame = 1000000;
    state_.rom.symbols.Clear();
    state_.rom.loaded = false;
    state_.rom.bin.clear();
    state_.rom.data.clear();
}

void SessionController::EjectCurrentRom() {
    if (state_.backend && state_.backend->GetCartridge().loaded) {
        PromptOrExecuteCartridgeAction(PendingCartridgeAction::Eject);
        return;
    }
    if (state_.backend) {
        state_.backend->Reset();
        state_.backend->Pause();
    }
    ::Console::Clear();
    state_.render.crtNeedsReset = true;
    state_.render.lastDisplayTex = 0;
    state_.rom.symbols.Clear();
    state_.rom.loaded = false;
    state_.rom.bin.clear();
    state_.rom.data.clear();
}

bool SessionController::ShouldPromptCartridgeSDSave() const {
    if (!state_.backend) {
        return false;
    }
    const auto& cart = state_.backend->GetCartridge();
    return cart.loaded && !cart.sdCardPath.empty() && state_.backend->GetSDCard().IsMounted() &&
           state_.backend->GetSDCard().IsModified();
}

void SessionController::PromptOrExecuteCartridgeAction(PendingCartridgeAction action) {
    if (ShouldPromptCartridgeSDSave()) {
        if (state_.backend) {
            state_.backend->Pause();
        }
        state_.popups.showCartridgeSavePrompt = true;
        state_.popups.pendingCartridgeAction = action;
        return;
    }

    switch (action) {
        case PendingCartridgeAction::Reset:
            ExecuteReset();
            break;
        case PendingCartridgeAction::Eject:
            ExecuteEjectCartridge();
            break;
        case PendingCartridgeAction::Exit:
            state_.requestExit = true;
            break;
        case PendingCartridgeAction::None:
            break;
    }
}

void SessionController::ConfirmCartridgeAction(bool saveChanges) {
    if (saveChanges && state_.backend) {
        const auto& cart = state_.backend->GetCartridge();
        if (cart.loaded && !cart.sdCardPath.empty()) {
            Core::CartridgeLoader::SaveSDToZip(cart);
        }
    }
    if (state_.backend) {
        state_.backend->GetSDCard().SetModified(false);
    }

    const auto action = state_.popups.pendingCartridgeAction;
    state_.popups.pendingCartridgeAction = PendingCartridgeAction::None;

    switch (action) {
        case PendingCartridgeAction::Reset:
            ExecuteReset();
            break;
        case PendingCartridgeAction::Eject:
            ExecuteEjectCartridge();
            break;
        case PendingCartridgeAction::Exit:
            state_.requestExit = true;
            break;
        case PendingCartridgeAction::None:
            break;
    }
}

bool SessionController::SaveState(const std::string& path) {
    if (!state_.backend) {
        return false;
    }
    state_.backend->Pause();
    if (!state_.backend->SaveState(path)) {
        state_.popups.showErrorSavingState = true;
        return false;
    }
    return true;
}

bool SessionController::LoadState(const std::string& path) {
    if (!state_.backend) {
        return false;
    }
    state_.backend->Pause();
    state_.backend->LoadState(path, state_.emulation.forceLoadSaveState);
    const auto loadResult = state_.backend->GetLastLoadResult();
    const bool loadedOk = loadResult == Core::SavestateLoadResult::Success ||
                          loadResult == Core::SavestateLoadResult::VersionMismatch ||
                          loadResult == Core::SavestateLoadResult::HashMismatch;
    if (loadedOk) {
        Control::SyncUIStateFromEmulator(state_);
    }
    if (loadResult != Core::SavestateLoadResult::Success) {
        state_.popups.showSavestateFeedback = true;
    }
    return loadedOk;
}

void SessionController::LoadScript(const std::string& path) {
    state_.script.path = path;
    state_.script.loaded = true;
    state_.script.showConsole = true;
    if (state_.backend) {
        state_.backend->Pause();
        state_.backend->GetScriptEngine().LoadAndRun(path);
    }
}

void SessionController::LoadScriptFromMemory(std::string_view filename, std::span<const uint8_t> bytes) {
    const std::string tempPath = "/tmp/" + std::string(filename);
    std::ofstream ofs(tempPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return;
    }
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    ofs.close();
    LoadScript(tempPath);
}

void SessionController::CreateAndMountSDImage(const std::string& path, bool downloadInBrowser) {
    std::string finalPath = path;
    if (finalPath.size() < 4 || finalPath.substr(finalPath.size() - 4) != ".img") {
        finalPath += ".img";
    }
    const std::string createPath = downloadInBrowser ? "temp.img" : finalPath;
    if (!Control::CreateFAT16Image(createPath)) {
        return;
    }
    if (downloadInBrowser) {
        std::ifstream ifs(createPath, std::ios::binary);
        std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        Frontend::Platform::DownloadBytes("new_sd.img", buffer);
    }
    MountSDImage(finalPath);
}

void SessionController::MountSDImage(const std::string& path) {
    if (Control::IsSDCardEnabled(state_) && state_.backend) {
        state_.backend->GetSDCard().Mount(path);
    } else {
        state_.popups.sdCardDisabled = true;
    }
}

void SessionController::MountSDImageFromMemory(std::string_view filename, std::span<const uint8_t> bytes) {
    if (!Control::IsSDCardEnabled(state_) || !state_.backend) {
        state_.popups.sdCardDisabled = true;
        return;
    }
    const std::string tempPath = "/tmp/" + std::string(filename);
    std::ofstream ofs(tempPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return;
    }
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    ofs.close();
    state_.backend->GetSDCard().Mount(tempPath);
    state_.popups.sdCardWebWarning = true;
}

void SessionController::RequestMountFolder(const std::string& folderPath) {
    const std::filesystem::path hostFolder(std::u8string(folderPath.begin(), folderPath.end()));
    if (folderPath.empty() || !std::filesystem::is_directory(hostFolder)) {
        return;
    }
    if (!Control::IsSDCardEnabled(state_)) {
        state_.popups.sdCardDisabled = true;
        return;
    }
    if (std::filesystem::exists(hostFolder / ".65C02_SIM_mount")) {
        Control::MountFolder(state_, folderPath, true);
    } else {
        state_.popups.sdCardMountSentinelWarning = true;
        state_.popups.sdCardPendingMountFolder = folderPath;
    }
}

void SessionController::ConfirmMountFolder(bool createSentinelAndAllowDeletion) {
    const std::string pending = state_.popups.sdCardPendingMountFolder;
    state_.popups.sdCardPendingMountFolder.clear();
    if (pending.empty()) {
        return;
    }
    if (createSentinelAndAllowDeletion) {
        Control::CreateMountSentinel(pending);
        Control::MountFolder(state_, pending, true);
    } else {
        Control::MountFolder(state_, pending, false);
    }
}

}  // namespace Control
