#include "Frontend/Control/CartridgeUtils.h"

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Frontend/Control/SymbolLoaderService.h"
#include "Hardware/Core/CartridgeLoader.h"
#include "Hardware/Core/Console.h"
#include "Hardware/Core/HardwareConstants.h"

namespace Control {

bool SaveDirtyCartridgeSDIfNeeded(Backend::IEmulatorBackend& backend) {
    const auto& cart = backend.GetCartridge();
    if (!cart.loaded || cart.sdCardPath.empty() || !backend.GetSDCard().IsMounted() ||
        !backend.GetSDCard().IsModified()) {
        return false;
    }
    Core::CartridgeLoader::SaveSDToZip(cart);
    backend.GetSDCard().SetModified(false);
    return true;
}

void ApplyCartridgeConfig(Backend::IEmulatorBackend& backend,
                          ROMState& rom,
                          EmulationState& emulation,
                          RenderState& render,
                          const Core::Cartridge& cart) {
    ::Console::Clear();
    SaveDirtyCartridgeSDIfNeeded(backend);

    backend.SetCartridge(cart);

    emulation.gpuEnabled = cart.config.gpuEnabled.value_or(false);
    emulation.instructionsPerFrame = cart.config.targetIPS.value_or(Hardware::kDefaultCpuClockHz);
    emulation.cycleAccurate = cart.config.cycleAccurate.value_or(true);
    emulation.sdEnabled = cart.config.sdEnabled.value_or(false);
    emulation.espEnabled = cart.config.espEnabled.value_or(false);
    backend.GetSID().EnableSound(cart.config.sidEnabled.value_or(true));
    backend.GetSID().SetModel(cart.config.sidModel.value_or(Hardware::SIDModel::MOS8580));

    backend.SetTargetIPS(emulation.instructionsPerFrame);
    backend.SetGPUEnabled(emulation.gpuEnabled);
    backend.SetSDEnabled(emulation.sdEnabled);
    backend.SetESPEnabled(emulation.espEnabled);
    backend.SetCycleAccurate(emulation.cycleAccurate);
    backend.ClearProfiler();

    if (!cart.sdCardPath.empty()) {
        backend.GetSDCard().Mount(cart.sdCardPath);
    }

    if (!cart.vramData.empty() && emulation.gpuEnabled) {
        render.vramNeedsRefresh = true;
    }

    rom.symbols.Clear();
    if (!cart.dbgFilePath.empty()) {
        SymbolLoaderService::LoadFromFile(rom, &backend, cart.dbgFilePath);
    }

    auto& storedCart = backend.GetCartridge();
    storedCart.dbgData.clear();
    storedCart.dbgData.shrink_to_fit();
}

}  // namespace Control
