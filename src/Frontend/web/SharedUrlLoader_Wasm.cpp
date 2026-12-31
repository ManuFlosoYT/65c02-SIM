#include "Frontend/web/SharedUrlLoader.h"

#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SharePayloadCodec.h"
#include "Frontend/Control/StorageScriptController.h"
#include "Frontend/web/BrowserFileBridge.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/Logger.h"

namespace Frontend {

namespace {
Control::AppState* g_appState = nullptr;
Control::RomCartridgeController* g_romController = nullptr;
Control::StorageScriptController* g_storageController = nullptr;
}  // namespace

void SharedUrlLoader::Init(Control::AppState* state,
                           Control::RomCartridgeController* romController,
                           Control::StorageScriptController* storageController) {
    g_appState = state;
    g_romController = romController;
    g_storageController = storageController;
    CheckUrlParameters();
}

void SharedUrlLoader::Reset() {
    g_appState = nullptr;
    g_romController = nullptr;
    g_storageController = nullptr;
}

void SharedUrlLoader::CheckUrlParameters() {
    BrowserFileBridge::CheckUrlHash();
}

bool SharedUrlLoader::LoadPayload(const uint8_t* data, size_t size) {
    if (g_appState == nullptr || g_romController == nullptr || g_storageController == nullptr ||
        data == nullptr || size == 0) {
        return false;
    }

    const std::vector<uint8_t> decoded =
        Control::SharePayloadCodec::DecodeZlibWithSizeHeader(std::span<const uint8_t>(data, size));
    const uint8_t* payloadData = decoded.data();
    const size_t payloadSize = decoded.size();

    if (payloadSize >= 4 && payloadData[0] == 'P' && payloadData[1] == 'K' &&
        payloadData[2] == 0x03 && payloadData[3] == 0x04) {
        if (g_romController->LoadRomOrCartridge("shared_demo.65c", decoded, false, false)) {
            if (g_appState->backend) {
                const auto& cart = g_appState->backend->GetCartridge();
                if (!cart.metadata.name.empty()) {
                    g_appState->rom.bin = cart.metadata.name;
                }
                g_appState->backend->Resume();
            }
            Core::Logger::Info("Loaded shared cartridge: {}", g_appState->rom.bin);
            BrowserFileBridge::ShowToast("Loaded demo from URL!");
            return true;
        }
        return false;
    }

    if (payloadSize >= Hardware::kSavestateMagic.size() &&
        std::memcmp(payloadData, Hardware::kSavestateMagic.data(), Hardware::kSavestateMagic.size()) == 0) {
        if (g_storageController->LoadSavestateFromMemory(std::span<const uint8_t>(payloadData, payloadSize))) {
            Core::Logger::Info("Loaded shared savestate.");
            BrowserFileBridge::ShowToast("Loaded state from URL!");
            return true;
        }
        return false;
    }

    if (g_romController->LoadRomOrCartridge("shared_demo.bin", decoded, false, false)) {
        if (g_appState->backend) {
            g_appState->backend->Resume();
        }
        Core::Logger::Info("Loaded shared ROM.");
        BrowserFileBridge::ShowToast("Loaded ROM from URL!");
        return true;
    }

    return false;
}

}  // namespace Frontend
