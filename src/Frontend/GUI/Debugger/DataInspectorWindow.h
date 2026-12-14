#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Frontend/GUI/Debugger/MemoryDataFormatter.h"
#include "Hardware/Core/Bus.h"

namespace GUI {

class DataInspectorPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::DataInspector; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Data Inspector"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    void DrawRangeControls(std::span<const Hardware::DeviceRegistration> devices, float scale);
    void DrawAsciiStringsView(const Backend::IEmulatorBackend& backend, const Hardware::Bus& bus);
    void DrawPointersView(const Hardware::Bus& bus, std::span<const Hardware::DeviceRegistration> devices);
    void DrawSignedIntegersView(const Hardware::Bus& bus);

    uint16_t startAddr_ = 0x0000;
    uint16_t endAddr_ = 0x00FF;
    int sizeMode_ = 0;
    DataWidth intWidth_ = DataWidth::Byte8;
    int selectedDeviceIdx_ = -1;

    const Backend::IEmulatorBackend* cachedBackend_ = nullptr;
    uint16_t cachedStartAddr_ = 0;
    uint16_t cachedEndAddr_ = 0;
    uint64_t cachedCycles_ = UINT64_MAX;
    std::vector<DetectedAsciiString> cachedStrings_;
};

}  // namespace GUI
