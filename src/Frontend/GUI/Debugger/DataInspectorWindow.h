#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Frontend/GUI/Debugger/MemoryDataFormatter.h"
#include "Hardware/Core/Bus.h"

namespace GUI {

enum class RangeEndMode : std::uint8_t {
    EndAddress = 0,
    ByteLength = 1
};

class DataInspectorPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::DataInspector; }
    [[nodiscard]] const char* Title() const noexcept override { return "Data Inspector"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    void DrawRangeControls(std::span<const Hardware::DeviceRegistration> devices, float scale);
    void DrawAsciiStringsView(const Backend::IEmulatorBackend& backend, const Hardware::Bus& bus, float scale);
    void DrawPointersView(const Hardware::Bus& bus, std::span<const Hardware::DeviceRegistration> devices, float scale);
    void DrawSignedIntegersView(const Backend::IEmulatorBackend& backend, const Hardware::Bus& bus, float scale);

    uint16_t startAddr_ = 0x0000;
    uint16_t endAddr_ = 0x00FF;
    RangeEndMode sizeMode_ = RangeEndMode::EndAddress;
    DataWidth intWidth_ = DataWidth::Byte8;
    int selectedDeviceIdx_ = -1;

    const Backend::IEmulatorBackend* cachedBackend_ = nullptr;
    uint16_t cachedStartAddr_ = 0;
    uint16_t cachedEndAddr_ = 0;
    uint64_t cachedCycles_ = UINT64_MAX;
    double lastStringsUpdateTime_ = -1.0;
    std::vector<DetectedAsciiString> cachedStrings_;

    const Backend::IEmulatorBackend* cachedArrayBackend_ = nullptr;
    uint16_t cachedArrayStart_ = 0;
    uint16_t cachedArrayEnd_ = 0;
    DataWidth cachedArrayWidth_ = DataWidth::Byte8;
    uint64_t cachedArrayCycles_ = UINT64_MAX;
    std::string cachedArraySnippet_;
};

}  // namespace GUI
