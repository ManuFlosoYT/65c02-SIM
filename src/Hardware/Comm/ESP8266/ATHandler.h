#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <string_view>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Comm/ESP8266/ATCommandParser.h"
#include "Hardware/Comm/ESP8266/VirtualWifiState.h"

namespace Hardware {

class ESP8266;
class NetworkLoop;

enum class ATState : uint8_t {
    Idle,
    WaitingCIPSENDData
};

enum class TrafficDirection : uint8_t {
    TX,
    RX,
    NetTX,
    NetRX
};

enum class TrafficChannel : uint8_t {
    ATCommand,
    ATResponse,
    DataPayload,
    TLS_HTTP,
    System
};

struct TrafficPacket {
    uint64_t timestampMs{0};
    TrafficDirection direction{TrafficDirection::TX};
    TrafficChannel channel{TrafficChannel::ATCommand};
    int linkId{-1};
    std::string tag;
    std::string payload;
};

class ATHandler {
public:
    explicit ATHandler(ESP8266* esp = nullptr);
    ~ATHandler() = default;

    ATHandler(const ATHandler&) = delete;
    ATHandler& operator=(const ATHandler&) = delete;
    ATHandler(ATHandler&&) = delete;
    ATHandler& operator=(ATHandler&&) = delete;

    void Reset();

    void HandleWrite(Byte data);
    void ProcessCommand(const std::string& cmd);

    void SetNetworkLoop(NetworkLoop* loop);
    [[nodiscard]] NetworkLoop* GetNetworkLoop() const;

    [[nodiscard]] inline bool IsMuxEnabled() const noexcept { return muxEnabled.load(std::memory_order_relaxed); }
    void SetMuxEnabled(bool enabled);

    [[nodiscard]] const VirtualWifiState& GetWifiState() const { return wifiState; }
    [[nodiscard]] VirtualWifiState& GetWifiState() { return wifiState; }

    [[nodiscard]] CWMode GetCWMode() const;
    void SetCWMode(CWMode mode);

    [[nodiscard]] bool IsWifiConnected() const;
    void SetWifiConnected(bool connected);

    [[nodiscard]] const std::string& GetConnectedSSID() const;
    void SetConnectedSSID(const std::string& ssid);

    [[nodiscard]] bool IsEchoEnabled() const;
    void SetEchoEnabled(bool enabled);

    [[nodiscard]] ATState GetState() const;
    void SetState(ATState state);

    [[nodiscard]] const std::string& GetCommandBuffer() const;
    void SetCommandBuffer(const std::string& buf);

    void EnqueueResponse(std::string_view response);
    void RecordTraffic(TrafficDirection dir, TrafficChannel ch, int linkId, std::string_view tag,
                       std::string_view payload);

    bool SaveState(std::ostream& out) const;
    bool LoadState(std::istream& inStream);

    void SetResponseCallback(std::function<void(const std::string&)> cb);
    [[nodiscard]] const std::string& GetLastResponse() const;

    static inline std::string_view ParseQuotedParam(std::string_view cmd, size_t& pos) noexcept {
        return ATCommandParser::ParseQuotedParam(cmd, pos);
    }
    static inline int ParseIntParam(std::string_view cmd, size_t& pos) noexcept {
        return ATCommandParser::ParseIntParam(cmd, pos);
    }

private:
    void ProcessCurrentCommandBuffer();
    void DispatchATCommand(std::string_view upper, std::string_view original);

    void HandleGMR();
    void HandleCWMode(std::string_view cmd);
    void HandleCWJAP(std::string_view cmd);
    void HandleCWLAP();
    void HandleCWQAP();
    void HandleCIFSR();
    void HandleCIPSTART(std::string_view cmd);
    void HandleCIPSEND(std::string_view cmd);
    void HandleCIPCLOSE(std::string_view cmd);
    void HandleCIPMUX(std::string_view cmd);
    void HandleCIPSTATUS();
    void HandleCIPSERVER(std::string_view cmd);
    void HandleHTTPCLIENT(std::string_view cmd);
    void HandlePing(std::string_view cmd);

    void PerformConnection(int linkId, std::string_view type, std::string_view host, int port,
                           std::string_view params, size_t pos);

    ESP8266* esp{nullptr};
    NetworkLoop* networkLoop{nullptr};

    std::string commandBuffer;
    std::string cipsendBuffer;
    std::string lastResponse;
    std::function<void(const std::string&)> responseCallback;
    VirtualWifiState wifiState;

    int cipsendLinkId{0};
    int cipsendLength{0};
    int cipsendReceived{0};
    ATState currentState{ATState::Idle};
    bool echoEnabled{true};
    std::atomic<bool> muxEnabled{false};
};

}  // namespace Hardware
