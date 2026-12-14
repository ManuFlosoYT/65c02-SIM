#include "Frontend/web/SharedUrlLoader.h"

#include <cstring>
#include <miniz.h>
#include <span>
#include <string>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/web/BrowserFileBridge.h"
#include "Hardware/Core/Logger.h"

namespace Frontend {

namespace {
Control::AppState* g_appState = nullptr;
Control::SessionController* g_session = nullptr;
}  // namespace

void SharedUrlLoader::Init(Control::AppState* state, Control::SessionController* session) {
    g_appState = state;
    g_session = session;
    CheckUrlParameters();
}

void SharedUrlLoader::Reset() {
    g_appState = nullptr;
    g_session = nullptr;
}

void SharedUrlLoader::CheckUrlParameters() {
    BrowserFileBridge::CheckUrlHash();
}

bool SharedUrlLoader::LoadPayload(const uint8_t* data, size_t size) {
    if (g_appState == nullptr || g_session == nullptr || data == nullptr || size == 0) {
        return false;
    }

    std::vector<uint8_t> uncompressed;
    const uint8_t* payloadData = data;
    size_t payloadSize = size;

    if (size > 4) {
        const uint32_t origSize = static_cast<uint32_t>(data[0]) |
                                  (static_cast<uint32_t>(data[1]) << 8) |
                                  (static_cast<uint32_t>(data[2]) << 16) |
                                  (static_cast<uint32_t>(data[3]) << 24);
        if (origSize > 0 && origSize <= 8U * 1024U * 1024U) {
            uncompressed.resize(origSize);
            mz_ulong destLen = origSize;
            if (mz_uncompress(uncompressed.data(), &destLen, data + 4, static_cast<mz_ulong>(size - 4)) == MZ_OK &&
                destLen == origSize) {
                payloadData = uncompressed.data();
                payloadSize = uncompressed.size();
            }
        }
    }

    if (payloadSize >= 4 && payloadData[0] == 'P' && payloadData[1] == 'K' &&
        payloadData[2] == 0x03 && payloadData[3] == 0x04) {
        std::vector<uint8_t> cartBytes(payloadData, payloadData + payloadSize);
        if (g_session->LoadRomOrCartridge("shared_demo.65c", cartBytes, false, false)) {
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

    if (payloadSize >= 11 && std::memcmp(payloadData, "SIM65C02SST", 11) == 0) {
        if (g_session->LoadSavestateFromMemory(std::span<const uint8_t>(payloadData, payloadSize))) {
            Core::Logger::Info("Loaded shared savestate.");
            BrowserFileBridge::ShowToast("Loaded state from URL!");
            return true;
        }
        return false;
    }

    std::vector<uint8_t> romBytes(payloadData, payloadData + payloadSize);
    if (g_session->LoadRomOrCartridge("shared_demo.bin", romBytes, false, false)) {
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
