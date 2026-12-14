#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>

#include "Hardware/Core/Bus.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct AppState;
}  // namespace Control

namespace Hardware {
class IBusDevice;
}  // namespace Hardware

namespace GUI {

enum class ManagedDeviceKind : std::uint8_t { Other, SDCard, ESP8266 };

class MemoryLayoutController {
public:
    [[nodiscard]] static ManagedDeviceKind ClassifyDevice(
        const Backend::IEmulatorBackend& backend, const Hardware::IBusDevice* device) noexcept;

    static void SetDeviceEnabled(Control::AppState& state, Hardware::DeviceRegistration& reg, bool enabled);

    [[nodiscard]] static std::expected<void, std::string> ApplyDeviceLayout(
        Backend::IEmulatorBackend& backend, std::span<const Hardware::DeviceRegistration> editDevices);
};

}  // namespace GUI
