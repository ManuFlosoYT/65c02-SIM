#include "Frontend/Control/RomCartridgeLoaderService.h"

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/CartridgeUtils.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Hardware/Core/CartridgeLoader.h"
#include "Hardware/Core/Console.h"
#include "Hardware/Core/Logger.h"

namespace Control {

std::expected<void, std::string> LoadBinaryRom(Backend::IEmulatorBackend& backend,
                                               ROMState& rom,
                                               const std::string& path,
                                               const std::vector<uint8_t>& data) {
    backend.WaitUntilSafeToMutate();
    std::string errorMsg;
    bool success = false;
    if (!data.empty()) {
        rom.data = data;
        success = backend.InitFromMemory(rom.data, path, errorMsg);
    } else {
        success = backend.Init(path, errorMsg);
    }

    if (!success) {
        Core::Logger::Error("Failed to load ROM: {}", errorMsg);
        return std::unexpected(errorMsg);
    }

    ::Console::Clear();
    rom.bin = path;
    rom.loaded = true;
    rom.symbols.Clear();
    backend.ClearProfiler();
    backend.ClearCartridge();
    return {};
}

std::expected<void, std::string> LoadCartridge(Backend::IEmulatorBackend& backend,
                                               ROMState& rom,
                                               EmulationState& emulation,
                                               RenderState& render,
                                               const std::string& path,
                                               const std::vector<uint8_t>& data) {
    backend.WaitUntilSafeToMutate();
    std::string errorMsg;
    Core::Cartridge cart;
    const bool loaded = !data.empty()
        ? Core::CartridgeLoader::LoadFromMemory(data.data(), data.size(), cart, errorMsg)
        : Core::CartridgeLoader::Load(path, cart, errorMsg);

    if (!loaded) {
        Core::Logger::Error("Failed to load cartridge: {}", errorMsg);
        return std::unexpected(errorMsg);
    }

    Control::ApplyCartridgeConfig(backend, rom, emulation, render, cart);
    if (!backend.InitFromMemory(cart.romData, cart.romFileName, errorMsg)) {
        Core::Logger::Error("Failed to init cartridge ROM: {}", errorMsg);
        return std::unexpected(errorMsg);
    }

    rom.bin = path;
    rom.loaded = true;
    backend.ClearProfiler();
    return {};
}

}  // namespace Control
