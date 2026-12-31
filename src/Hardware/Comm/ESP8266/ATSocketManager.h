#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include <asio.hpp>

#include "Hardware/Comm/ESP8266/ATConnection.h"

namespace Hardware {

class IESPModemSink;
class ATHttpClient;

static constexpr int kMaxConnections = 5;

class ATSocketManager {
public:
    explicit ATSocketManager(IESPModemSink& esp);
    ~ATSocketManager();

    ATSocketManager(const ATSocketManager&) = delete;
    ATSocketManager& operator=(const ATSocketManager&) = delete;
    ATSocketManager(ATSocketManager&&) = delete;
    ATSocketManager& operator=(ATSocketManager&&) = delete;

    void Reset();

    void SetHttpClient(ATHttpClient* client) { httpClient = client; }

    void ConnectTCP(int linkId, std::string_view host, int port);
    void ConnectUDP(int linkId, std::string_view host, int port, int localPort, int mode);
    void ConnectSSL(int linkId, std::string_view host, int port);
    void DisconnectLink(int linkId);
    void DisconnectAll();
    void SendDataOnLink(int linkId, std::string_view data);

    void StartServer(int port);
    void StopServer();

    [[nodiscard]] bool IsAnyConnectionActive() const;
    [[nodiscard]] bool IsConnectionActive(int linkId) const;
    [[nodiscard]] bool GetConnectionStatus(int linkId, std::string& outProtocol, std::string& outHost,
                                           int& outPort) const;

    [[nodiscard]] std::string GetLocalIP();

private:
    asio::io_context& EnsureIoContext();
    static void CancelAndCloseConnection(ATConnection& conn);
    static void StopAndCloseConnection(ATConnection& conn);
    void SendConnectResponse(int linkId);
    void WaitForRxBuffer(const ATConnection& conn) const;
    template <typename SocketT>
    bool HandleRxError(int linkId, ATConnection& conn, SocketT* waitSocket);

    void RxLoopTCP(int linkId);
    void RxLoopUDP(int linkId);
    void AcceptLoop();

    IESPModemSink& esp;
    ATHttpClient* httpClient{nullptr};

    std::optional<asio::io_context> ioContext;
    std::array<ATConnection, kMaxConnections> connections;

    std::unique_ptr<asio::ip::tcp::acceptor> serverAcceptor;
    std::thread acceptThread;
    std::atomic<bool> serverRunning{false};
};

}  // namespace Hardware
