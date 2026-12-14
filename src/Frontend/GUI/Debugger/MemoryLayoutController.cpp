#include "Frontend/GUI/Debugger/MemoryLayoutController.h"

#include <exception>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/AppState.h"

namespace GUI {

ManagedDeviceKind MemoryLayoutController::ClassifyDevice(
    const Backend::IEmulatorBackend& backend, const Hardware::IBusDevice* device) noexcept {
    if (device == nullptr) {
        return ManagedDeviceKind::Other;
    }
    if (device == &backend.GetSDCard()) {
        return ManagedDeviceKind::SDCard;
    }
    if (device == &backend.GetESP8266()) {
        return ManagedDeviceKind::ESP8266;
    }
    return ManagedDeviceKind::Other;
}

void MemoryLayoutController::SetDeviceEnabled(Control::AppState& state, Hardware::DeviceRegistration& reg, bool enabled) {
    reg.enabled = enabled;
    if (!state.backend) {
        return;
    }
    switch (ClassifyDevice(*state.backend, reg.device)) {
        case ManagedDeviceKind::SDCard:
            state.backend->SetSDEnabled(enabled);
            state.emulation.sdEnabled = enabled;
            break;
        case ManagedDeviceKind::ESP8266:
            state.backend->SetESPEnabled(enabled);
            state.emulation.espEnabled = enabled;
            break;
        case ManagedDeviceKind::Other:
            break;
    }
}

std::expected<void, std::string> MemoryLayoutController::ApplyDeviceLayout(
    Backend::IEmulatorBackend& backend, std::span<const Hardware::DeviceRegistration> editDevices) {
    const bool wasRunning = !backend.IsPaused();
    if (wasRunning) {
        backend.Pause();
    }

    Hardware::Bus& bus = backend.GetMem();
    std::vector<Hardware::DeviceRegistration> previousDevices = bus.GetRegisteredDevices();

    try {
        backend.WaitUntilSafeToMutate();
        bus.GetRegisteredDevices().assign(editDevices.begin(), editDevices.end());
        bus.RebuildDeviceMap();
        backend.GetCPU().Reset();
        backend.GetCPU().PC = static_cast<uint16_t>(bus.ReadDirect(0xFFFC) | (bus.ReadDirect(0xFFFD) << 8));
        backend.GetCPU().UpdatePagePtr(bus);
        if (wasRunning) {
            backend.Resume();
        }
        return {};
    } catch (const std::exception& e) {
        // Restore prior device table and execution state before surfacing the collision error.
        bus.GetRegisteredDevices() = std::move(previousDevices);
        try {
            bus.RebuildDeviceMap();
        } catch (...) {
        }
        if (wasRunning) {
            backend.Resume();
        }
        return std::unexpected(std::string(e.what()));
    }
}

}  // namespace GUI
