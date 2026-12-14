#include "Frontend/Control/RomCartridgeController.h"

#include <filesystem>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/BackendLifecycleController.h"
#include "Frontend/Control/CartridgeUtils.h"
#include "Frontend/Control/RomCartridgeLoaderService.h"
#include "Frontend/Control/SymbolLoaderService.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Hardware/Core/CartridgeLoader.h"
#include "Hardware/Core/Console.h"

namespace Control {

RomCartridgeController::RomCartridgeController(AppState& state, BackendLifecycleController& lifecycle) noexcept
    : state_(state), lifecycle_(lifecycle) {}

void RomCartridgeController::EnsureStartedWithInitialRom() {
    if (state_.backendStatus != AppState::BackendStatus::Uninitialized) {
        return;
    }
    state_.backendStatus = AppState::BackendStatus::Initializing;
    if (!lifecycle_.CreateBackend(state_.cachedSidSampleRate)) {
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

bool RomCartridgeController::LoadRomOrCartridge(const std::string& path,
                                                  const std::vector<uint8_t>& data,
                                                  bool showLoadedPopup,
                                                  bool showErrorPopup) {
    if (!state_.backend && !lifecycle_.CreateBackend(state_.cachedSidSampleRate)) {
        if (showErrorPopup) {
            state_.popups.showErrorLoadingRom = true;
        }
        return false;
    }

    const bool isCartridge = path.ends_with(".65c") || path.ends_with(".c65");
    const auto result = isCartridge
        ? Control::LoadCartridge(*state_.backend, state_.rom, state_.emulation, state_.render, path, data)
        : Control::LoadBinaryRom(*state_.backend, state_.rom, path, data);

    if (result) {
        if (isCartridge && showLoadedPopup) {
            state_.popups.showCartridgeLoaded = true;
        }
        return true;
    }

    lifecycle_.TriggerBackendError(result.error(), false);
    if (showErrorPopup) {
        state_.popups.showErrorLoadingRom = true;
    }
    return false;
}

void RomCartridgeController::ExecuteReset() {
    state_.popups.ResetWatchdog();
    const bool wasRunning = state_.backend && !state_.backend->IsPaused();

    if (state_.backend) {
        Control::SaveDirtyCartridgeSDIfNeeded(*state_.backend);
    }

    static const Core::Cartridge emptyCart;
    Core::Cartridge cart = state_.backend ? state_.backend->GetCartridge() : emptyCart;
    const bool hadCartridge = cart.loaded;
    const std::string romBin = state_.rom.bin;
    const std::vector<uint8_t> romData = state_.rom.data;
    const bool hadRom = state_.rom.loaded;

    lifecycle_.RecreateBackend(state_.cachedSidSampleRate);

    ::Console::Clear();
    state_.render.crtNeedsReset = true;

    SymbolLoaderService::SyncToBackend(state_.rom, state_.backend.get());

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
        if (state_.backend) {
            Control::ApplyCartridgeConfig(*state_.backend, state_.rom, state_.emulation, state_.render, cart);
            std::string errorMsg;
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

void RomCartridgeController::ExecuteEjectCartridge() {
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

void RomCartridgeController::EjectCurrentRom() {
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
    state_.rom.symbols.Clear();
    state_.rom.loaded = false;
    state_.rom.bin.clear();
    state_.rom.data.clear();
}

bool RomCartridgeController::ShouldPromptCartridgeSDSave() const {
    if (!state_.backend) {
        return false;
    }
    const auto& cart = state_.backend->GetCartridge();
    return cart.loaded && !cart.sdCardPath.empty() && state_.backend->GetSDCard().IsMounted() &&
           state_.backend->GetSDCard().IsModified();
}

void RomCartridgeController::PromptOrExecuteCartridgeAction(PendingCartridgeAction action) {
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

void RomCartridgeController::ConfirmCartridgeAction(bool saveChanges) {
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

}  // namespace Control
