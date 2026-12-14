#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Comm/ESP8266/ESP8266.h"

namespace GUI {

enum class SnifferDirectionFilter : std::uint8_t {
    All = 0,
    TX,
    RX,
    NetTX,
    NetRX
};

class NetworkSnifferPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::NetworkSniffer; }
    [[nodiscard]] const char* Title() const noexcept override { return "Network Sniffer"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Reset() override;
    void Draw(DebuggerContext& ctx) override;

private:
    void RefreshFilteredIndices();
    void RefreshHexDump(int packetIdx, std::string_view payload);

    const Hardware::ESP8266* lastEsp_ = nullptr;
    uint64_t lastVersion_ = UINT64_MAX;
    std::vector<Hardware::TrafficPacket> cachedPackets_;

    SnifferDirectionFilter filterDirection_ = SnifferDirectionFilter::All;
    std::array<char, 128> searchFilter_{};
    bool autoScroll_ = true;
    int selectedPacketIndex_ = -1;

    uint64_t cachedFilteredVersion_ = UINT64_MAX;
    SnifferDirectionFilter cachedFilterDir_ = SnifferDirectionFilter::All;
    std::string cachedSearchFilter_;
    std::vector<size_t> cachedFilteredIndices_;

    int cachedHexPacketIdx_ = -1;
    uint64_t cachedHexVersion_ = UINT64_MAX;
    std::vector<std::string> cachedHexLines_;
};

}  // namespace GUI
