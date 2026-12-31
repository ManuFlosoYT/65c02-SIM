#pragma once

#include <string>
#include <string_view>

#include "Hardware/Comm/ESP8266/ATSocketManager.h"
#include "Hardware/Comm/ESP8266/ATHttpClient.h"
#include "Hardware/Comm/ESP8266/ATPingService.h"

namespace Hardware {

class IESPModemSink;

class NetworkLoop {
public:
    explicit NetworkLoop(IESPModemSink& esp);
    ~NetworkLoop();

    NetworkLoop(const NetworkLoop&) = delete;
    NetworkLoop& operator=(const NetworkLoop&) = delete;
    NetworkLoop(NetworkLoop&&) = delete;
    NetworkLoop& operator=(NetworkLoop&&) = delete;

    void Reset();

    void ConnectTCP(int linkId, std::string_view host, int port);
    void ConnectUDP(int linkId, std::string_view host, int port, int localPort, int mode);
    void ConnectSSL(int linkId, std::string_view host, int port);
    void DisconnectLink(int linkId);
    void DisconnectAll();
    void SendDataOnLink(int linkId, std::string_view data);

    void StartServer(int port);
    void StopServer();

    void StartPing(std::string_view host);

    void StartHttpClientRequest(int opt, int contentType, std::string_view url,
                                std::string_view host, std::string_view path,
                                std::string_view postData);

    [[nodiscard]] bool IsAnyConnectionActive() const;
    [[nodiscard]] bool IsConnectionActive(int linkId) const;
    [[nodiscard]] bool GetConnectionStatus(int linkId, std::string& outProtocol, std::string& outHost,
                                           int& outPort) const;

    [[nodiscard]] std::string GetLocalIP();

private:
    ATSocketManager socketManager;
    ATHttpClient httpClient;
    ATPingService pingService;
};

}  // namespace Hardware
