#include "Frontend/GUI/Debugger/MemoryLayoutController.h"

#include <exception>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Hardware/Core/ByteUtils.h"
#include "Hardware/Core/HardwareConstants.h"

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

std::expected<void, std::string> MemoryLayoutController::ApplyDeviceLayout(
    Backend::IEmulatorBackend& backend,
    Control::EmulationState& emulation,
    std::span<const Hardware::DeviceRegistration> editDevices) {
    const bool wasRunning = !backend.IsPaused();
    if (wasRunning) {
        backend.Pause();
    }

    Hardware::Bus& bus = backend.GetMem();
    std::vector<Hardware::DeviceRegistration> previousDevices = bus.GetRegisteredDevices();
    const bool prevSdEnabled = backend.IsSDEnabled();
    const bool prevEspEnabled = backend.IsESPEnabled();

    bool newSdEnabled = prevSdEnabled;
    bool newEspEnabled = prevEspEnabled;
    for (const auto& reg : editDevices) {
        switch (ClassifyDevice(backend, reg.device)) {
            case ManagedDeviceKind::SDCard:
                newSdEnabled = reg.enabled;
                break;
            case ManagedDeviceKind::ESP8266:
                newEspEnabled = reg.enabled;
                break;
            case ManagedDeviceKind::Other:
                break;
        }
    }

    try {
        backend.WaitUntilSafeToMutate();
        if (newSdEnabled != prevSdEnabled) {
            backend.SetSDEnabled(newSdEnabled);
        }
        if (newEspEnabled != prevEspEnabled) {
            backend.SetESPEnabled(newEspEnabled);
        }
        bus.GetRegisteredDevices().assign(editDevices.begin(), editDevices.end());
        bus.RebuildDeviceMap();
        backend.GetCPU().Reset();
        backend.GetCPU().PC = Hardware::ByteUtils::MakeWord(
            bus.ReadDirect(Hardware::kVectorReset),
            bus.ReadDirect(static_cast<Hardware::Word>(Hardware::kVectorReset + 1U)));
        backend.GetCPU().UpdatePagePtr(bus);
        emulation.sdEnabled = newSdEnabled;
        emulation.espEnabled = newEspEnabled;
        if (wasRunning) {
            backend.Resume();
        }
        return {};
    } catch (const std::exception& e) {
        // Restore prior device table and execution state before surfacing the collision error.
        try {
            if (backend.IsSDEnabled() != prevSdEnabled) {
                backend.SetSDEnabled(prevSdEnabled);
            }
            if (backend.IsESPEnabled() != prevEspEnabled) {
                backend.SetESPEnabled(prevEspEnabled);
            }
            bus.GetRegisteredDevices() = std::move(previousDevices);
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
