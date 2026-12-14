#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Comm/ESP8266/ESP8266.h"

namespace GUI {

class NetworkSnifferPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::NetworkSniffer; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Network Sniffer"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    const Hardware::ESP8266* lastEsp_ = nullptr;
    uint64_t lastVersion_ = UINT64_MAX;
    std::vector<Hardware::TrafficPacket> cachedPackets_;
};

}  // namespace GUI
