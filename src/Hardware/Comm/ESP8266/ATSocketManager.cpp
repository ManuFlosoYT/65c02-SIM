#include "Hardware/Comm/ESP8266/ATSocketManager.h"
#include "Hardware/Comm/ESP8266/ESP8266.h"
#include "Hardware/Comm/ESP8266/ATHttpClient.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <thread>

namespace Hardware {

ATSocketManager::ATSocketManager(ESP8266& espRef)
    : esp(espRef)
#ifndef TARGET_WASM
      ,
      sslContext(asio::ssl::context::sslv23)
#endif
{
#ifndef TARGET_WASM
    sslContext.set_default_verify_paths();
#endif
}

ATSocketManager::~ATSocketManager() {
    Reset();
}

void ATSocketManager::Reset() {
    StopServer();
    DisconnectAll();
}

void ATSocketManager::ConnectTCP(int linkId, std::string_view host, int port) {
    if (linkId < 0 || linkId >= kMaxConnections) {
        esp.EnqueueResponse("\r\nID ERROR\r\nERROR\r\n");
        return;
    }
    auto& conn = connections.at(linkId);

    {
        std::lock_guard<std::recursive_mutex> lock(conn.rxThreadMutex);
        conn.StopRxThread();
        conn.tcpSocket = std::make_unique<asio::ip::tcp::socket>(ioContext);

        asio::ip::tcp::resolver resolver(ioContext);
        asio::error_code dnsErrCode;

        auto endpoints = resolver.resolve(asio::ip::tcp::v4(), host, std::to_string(port), dnsErrCode);
        if (dnsErrCode) {
            conn.tcpSocket.reset();
            esp.EnqueueResponse("\r\nDNS Fail\r\nERROR\r\n");
            return;
        }

        asio::error_code connectErrCode;
        asio::connect(*conn.tcpSocket, endpoints, connectErrCode);
        if (connectErrCode) {
            conn.tcpSocket.reset();
            esp.EnqueueResponse("\r\nERROR\r\n");
            return;
        }

        asio::error_code nbErrCode;
        conn.tcpSocket->non_blocking(true, nbErrCode);

        conn.isHttps = false;
        conn.protocol = "TCP";
        conn.remoteHost.assign(host);
        conn.remotePort = port;
        conn.active.store(true, std::memory_order_release);
        conn.rxThread = std::thread(&ATSocketManager::RxLoopTCP, this, linkId);
    }

    if (esp.IsMuxEnabled()) {
        esp.EnqueueResponse(std::to_string(linkId) + ",CONNECT\r\n\r\nOK\r\n");
    } else {
        esp.EnqueueResponse("CONNECT\r\n\r\nOK\r\n");
    }
}

void ATSocketManager::ConnectUDP(int linkId, std::string_view host, int port, int localPort, int mode) {
    if (linkId < 0 || linkId >= kMaxConnections) {
        esp.EnqueueResponse("\r\nID ERROR\r\nERROR\r\n");
        return;
    }
    auto& conn = connections.at(linkId);

    {
        std::lock_guard<std::recursive_mutex> lock(conn.rxThreadMutex);
        conn.StopRxThread();
        conn.udpSocket = std::make_unique<asio::ip::udp::socket>(ioContext);

        asio::error_code openErrCode;
        openErrCode = conn.udpSocket->open(asio::ip::udp::v4(), openErrCode);
        if (openErrCode) {
            conn.udpSocket.reset();
            esp.EnqueueResponse("\r\nERROR\r\n");
            return;
        }

        conn.udpSocket->non_blocking(true, openErrCode);
        if (openErrCode) {
            conn.udpSocket.reset();
            esp.EnqueueResponse("\r\nERROR\r\n");
            return;
        }

        if (localPort > 0) {
            asio::error_code bindErrCode;
            bindErrCode = conn.udpSocket->bind(
                asio::ip::udp::endpoint(asio::ip::udp::v4(), static_cast<unsigned short>(localPort)), bindErrCode);
            if (bindErrCode) {
                conn.udpSocket.reset();
                esp.EnqueueResponse("\r\nERROR\r\n");
                return;
            }
        }

        asio::ip::udp::resolver resolver(ioContext);
        asio::error_code dnsErrCode;
        auto endpoints = resolver.resolve(asio::ip::udp::v4(), host, std::to_string(port), dnsErrCode);

        if (dnsErrCode) {
            conn.udpSocket.reset();
            esp.EnqueueResponse("\r\nDNS Fail\r\nERROR\r\n");
            return;
        }

        {
            std::lock_guard<std::mutex> ioLock(conn.ioMutex);
            conn.udpRemoteEndpoint = *endpoints.begin();
        }
        conn.udpMode = mode;
        conn.isHttps = false;
        conn.protocol = "UDP";
        conn.remoteHost.assign(host);
        conn.remotePort = port;
        conn.active.store(true, std::memory_order_release);
        conn.rxThread = std::thread(&ATSocketManager::RxLoopUDP, this, linkId);
    }

    if (esp.IsMuxEnabled()) {
        esp.EnqueueResponse(std::to_string(linkId) + ",CONNECT\r\n\r\nOK\r\n");
    } else {
        esp.EnqueueResponse("CONNECT\r\n\r\nOK\r\n");
    }
}

#ifndef TARGET_WASM
void ATSocketManager::ConnectSSL(int linkId, std::string_view host, int port) {
    if (linkId < 0 || linkId >= kMaxConnections) {
        esp.EnqueueResponse("\r\nID ERROR\r\nERROR\r\n");
        return;
    }
    auto& conn = connections.at(linkId);

    {
        std::lock_guard<std::recursive_mutex> lock(conn.rxThreadMutex);
        conn.StopRxThread();

        if (host.empty() || port <= 0) {
            esp.EnqueueResponse("\r\nERROR\r\n");
            return;
        }

        conn.isHttps = true;
        conn.protocol = "SSL";
        conn.remoteHost.assign(host);
        conn.remotePort = port;
        conn.active.store(true, std::memory_order_release);
    }

    if (esp.IsMuxEnabled()) {
        esp.EnqueueResponse(std::to_string(linkId) + ",CONNECT\r\n\r\nOK\r\n");
    } else {
        esp.EnqueueResponse("CONNECT\r\n\r\nOK\r\n");
    }
}
#endif

void ATSocketManager::DisconnectLink(int linkId) {
    if (linkId >= 0 && linkId < kMaxConnections) {
        connections.at(linkId).StopRxThread();
    }
}

void ATSocketManager::DisconnectAll() {
    for (int i = 0; i < kMaxConnections; ++i) {
        connections.at(i).StopRxThread();
    }
}

void ATSocketManager::SendDataOnLink(int linkId, std::string_view data) {
    if (linkId < 0 || linkId >= kMaxConnections) {
        return;
    }
    auto& conn = connections.at(linkId);

#ifndef TARGET_WASM
    bool isHttpsLink = false;
    std::string httpsHost;
    int httpsPort = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(conn.rxThreadMutex);
        if (!conn.active.load(std::memory_order_acquire)) {
            return;
        }
        if (conn.isHttps) {
            isHttpsLink = true;
            httpsHost = conn.remoteHost;
            httpsPort = conn.remotePort;
        }
    }

    if (isHttpsLink && (data.starts_with("GET ") || data.starts_with("POST ") || data.starts_with("HEAD ") ||
                        data.starts_with("PUT ") || data.starts_with("DELETE ") || data.starts_with("PATCH "))) {
        if (httpClient) {
            // Call outside conn.rxThreadMutex so joining a previous httpsThread cannot deadlock with DisconnectLink.
            httpClient->StartHttpsRequest(linkId, httpsHost, httpsPort, data);
        }
        return;
    }
#endif

    if (!esp.IsSnifferPaused()) {
        esp.RecordTraffic(TrafficDirection::NetTX, TrafficChannel::DataPayload, linkId,
                          "DATA (" + std::to_string(data.size()) + " B)", data);
    }

    asio::error_code sendErrCode;
    {
        std::lock_guard<std::recursive_mutex> lock(conn.rxThreadMutex);
        if (!conn.active.load(std::memory_order_acquire)) {
            return;
        }
        std::lock_guard<std::mutex> ioLock(conn.ioMutex);
        if (conn.tcpSocket && conn.tcpSocket->is_open()) {
            asio::write(*conn.tcpSocket, asio::buffer(data), sendErrCode);
#ifndef TARGET_WASM
        } else if (conn.sslStream) {
            asio::write(*conn.sslStream, asio::buffer(data), sendErrCode);
#endif
        } else if (conn.udpSocket && conn.udpSocket->is_open()) {
            conn.udpSocket->send_to(asio::buffer(data), conn.udpRemoteEndpoint, 0, sendErrCode);
        }

        if (sendErrCode) {
            conn.active.store(false, std::memory_order_release);
        }
    }

    if (sendErrCode) {
        esp.EnqueueResponse("\r\nSEND FAIL\r\n");
    }
}

void ATSocketManager::RxLoopTCP(int linkId) {
    auto& conn = connections.at(linkId);
    std::array<Byte, 1024> buffer{};

    while (conn.active.load(std::memory_order_acquire)) {
        while (conn.active.load(std::memory_order_acquire)) {
            if (esp.IsRxBufferFull()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            } else {
                break;
            }
        }
        if (!conn.active.load(std::memory_order_acquire)) break;

        asio::error_code rxErrCode;
        size_t numBytes = 0;
        {
            std::lock_guard<std::mutex> ioLock(conn.ioMutex);
            if (!conn.active.load(std::memory_order_acquire) || !conn.tcpSocket) {
                break;
            }
            numBytes = conn.tcpSocket->read_some(asio::buffer(buffer), rxErrCode);
        }

        if (numBytes > 0) {
            esp.EnqueueIPD(linkId, reinterpret_cast<const char*>(buffer.data()), numBytes);
        }

        if (rxErrCode) {
            if (rxErrCode == asio::error::would_block || rxErrCode == asio::error::try_again) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            conn.active.store(false, std::memory_order_release);
            esp.EnqueueLinkClosedResponse(linkId);
            break;
        }
    }
}

#ifndef TARGET_WASM
void ATSocketManager::RxLoopSSL(int linkId) {
    auto& conn = connections.at(linkId);
    std::array<Byte, 1024> buffer{};

    while (conn.active.load(std::memory_order_acquire)) {
        while (conn.active.load(std::memory_order_acquire)) {
            if (esp.IsRxBufferFull()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            } else {
                break;
            }
        }
        if (!conn.active.load(std::memory_order_acquire)) break;

        asio::error_code rxErrCode;
        size_t numBytes = 0;
        {
            std::lock_guard<std::mutex> ioLock(conn.ioMutex);
            if (!conn.active.load(std::memory_order_acquire) || !conn.sslStream) {
                break;
            }
            numBytes = conn.sslStream->read_some(asio::buffer(buffer), rxErrCode);
        }

        if (numBytes > 0) {
            esp.EnqueueIPD(linkId, reinterpret_cast<const char*>(buffer.data()), numBytes);
        } else {
            if (rxErrCode == asio::error::would_block || rxErrCode == asio::error::try_again) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            conn.active.store(false, std::memory_order_release);
            esp.EnqueueLinkClosedResponse(linkId);
            break;
        }
    }
}
#endif

void ATSocketManager::RxLoopUDP(int linkId) {
    auto& conn = connections.at(linkId);
    std::array<Byte, 1024> buffer{};

    while (conn.active.load(std::memory_order_acquire)) {
        while (conn.active.load(std::memory_order_acquire)) {
            if (esp.IsRxBufferFull()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            } else {
                break;
            }
        }
        if (!conn.active.load(std::memory_order_acquire)) break;

        asio::error_code rxErrCode;
        size_t numBytes = 0;
        {
            std::lock_guard<std::mutex> ioLock(conn.ioMutex);
            if (!conn.active.load(std::memory_order_acquire) || !conn.udpSocket) {
                break;
            }
            asio::ip::udp::endpoint senderEndpoint;
            numBytes = conn.udpSocket->receive_from(asio::buffer(buffer), senderEndpoint, 0, rxErrCode);
            if (!rxErrCode && numBytes > 0 && (conn.udpMode == 1 || conn.udpMode == 2)) {
                conn.udpRemoteEndpoint = senderEndpoint;
            }
        }

        if (rxErrCode) {
            if (rxErrCode == asio::error::would_block || rxErrCode == asio::error::try_again) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            conn.active.store(false, std::memory_order_release);
            esp.EnqueueLinkClosedResponse(linkId);
            break;
        }

        if (numBytes > 0) {
            esp.EnqueueIPD(linkId, reinterpret_cast<const char*>(buffer.data()), numBytes);
        }
    }
}

void ATSocketManager::StartServer(int port) {
    StopServer();

    asio::error_code serverErrCode;
    serverAcceptor = std::make_unique<asio::ip::tcp::acceptor>(ioContext);

    serverErrCode = serverAcceptor->open(asio::ip::tcp::v4(), serverErrCode);
    if (serverErrCode) {
        serverAcceptor.reset();
        esp.EnqueueResponse("\r\nERROR\r\n");
        return;
    }

    serverAcceptor->set_option(asio::socket_base::reuse_address(true));

    serverErrCode = serverAcceptor->bind(asio::ip::tcp::endpoint(asio::ip::tcp::v4(), static_cast<unsigned short>(port)), serverErrCode);
    if (serverErrCode) {
        serverAcceptor.reset();
        esp.EnqueueResponse("\r\nERROR\r\n");
        return;
    }

    serverErrCode = serverAcceptor->listen(asio::socket_base::max_listen_connections, serverErrCode);
    if (serverErrCode) {
        serverAcceptor.reset();
        esp.EnqueueResponse("\r\nERROR\r\n");
        return;
    }

    serverAcceptor->non_blocking(true, serverErrCode);
    if (serverErrCode) {
        serverAcceptor.reset();
        esp.EnqueueResponse("\r\nERROR\r\n");
        return;
    }

    serverRunning = true;
    esp.EnqueueResponse("\r\nOK\r\n");
    acceptThread = std::thread(&ATSocketManager::AcceptLoop, this);
}

void ATSocketManager::StopServer() {
    serverRunning = false;
    if (serverAcceptor && serverAcceptor->is_open()) {
        asio::error_code serverErrCode;
        serverErrCode = serverAcceptor->close(serverErrCode);
        (void)serverErrCode;
    }
    if (acceptThread.joinable()) {
        acceptThread.join();
    }
    serverAcceptor.reset();
}

void ATSocketManager::AcceptLoop() {
    auto socket = std::make_unique<asio::ip::tcp::socket>(ioContext);
    while (serverRunning) {
        asio::error_code acceptErrCode;
        serverAcceptor->accept(*socket, acceptErrCode);

        if (acceptErrCode) {
            if (acceptErrCode == asio::error::would_block || acceptErrCode == asio::error::try_again) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            if (!serverRunning) {
                break;
            }
            continue;
        }

        int claimedId = -1;
        for (int i = 0; i < kMaxConnections; ++i) {
            auto& conn = connections.at(i);
            // Lock each candidate slot before inspecting active to eliminate the FindFreeLinkId TOCTOU race.
            std::unique_lock<std::recursive_mutex> lock(conn.rxThreadMutex, std::try_to_lock);
            if (!lock.owns_lock() || conn.active.load(std::memory_order_acquire)) {
                continue;
            }
            conn.StopRxThread();
            asio::error_code nbErrCode;
            socket->non_blocking(true, nbErrCode);
            conn.tcpSocket = std::move(socket);

            asio::error_code epErrCode;
            auto remoteEp = conn.tcpSocket->remote_endpoint(epErrCode);
            conn.isHttps = false;
            conn.protocol = "TCP";
            conn.remoteHost = epErrCode ? "unknown" : remoteEp.address().to_string();
            conn.remotePort = epErrCode ? 0 : static_cast<int>(remoteEp.port());
            conn.active.store(true, std::memory_order_release);
            conn.rxThread = std::thread(&ATSocketManager::RxLoopTCP, this, i);
            claimedId = i;
            break;
        }

        if (claimedId >= 0) {
            esp.EnqueueResponse(std::to_string(claimedId) + ",CONNECT\r\n");
            socket = std::make_unique<asio::ip::tcp::socket>(ioContext);
        } else {
            asio::error_code closeErr;
            socket->close(closeErr);
        }
    }
}

int ATSocketManager::FindFreeLinkId() const {
    for (int i = 0; i < kMaxConnections; ++i) {
        if (!connections.at(i).active) {
            return i;
        }
    }
    return -1;
}

bool ATSocketManager::IsAnyConnectionActive() const {
    for (int i = 0; i < kMaxConnections; ++i) {
        if (connections.at(i).active) {
            return true;
        }
    }
    return false;
}

bool ATSocketManager::IsConnectionActive(int linkId) const {
    if (linkId < 0 || linkId >= kMaxConnections) {
        return false;
    }
    return connections.at(linkId).active;
}

const ATConnection& ATSocketManager::GetConnection(int linkId) const {
    return connections.at(linkId);
}

bool ATSocketManager::GetConnectionStatus(int linkId, std::string& outProtocol, std::string& outHost,
                                          int& outPort) const {
    if (linkId < 0 || linkId >= kMaxConnections) {
        return false;
    }
    const auto& conn = connections.at(linkId);
    std::lock_guard<std::recursive_mutex> lock(conn.rxThreadMutex);
    if (!conn.active.load(std::memory_order_acquire)) {
        return false;
    }
    outProtocol = conn.protocol;
    outHost = conn.remoteHost;
    outPort = conn.remotePort;
    return true;
}

std::string ATSocketManager::GetLocalIP() {
    std::string localIp = "127.0.0.1";
    try {
        asio::ip::udp::socket socket(ioContext);
        socket.connect(asio::ip::udp::endpoint(asio::ip::make_address("8.8.8.8"), 53));
        localIp = socket.local_endpoint().address().to_string();
    } catch (...) {
    }
    return localIp;
}

}  // namespace Hardware
