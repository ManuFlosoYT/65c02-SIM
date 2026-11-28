#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <asio.hpp>
#ifndef TARGET_WASM
#include <asio/ssl.hpp>
#endif

namespace Hardware {

struct alignas(64) ATConnection {
    std::unique_ptr<asio::ip::tcp::socket> tcpSocket;
#ifndef TARGET_WASM
    std::unique_ptr<asio::ssl::stream<asio::ip::tcp::socket>> sslStream;
#endif
    std::unique_ptr<asio::ip::udp::socket> udpSocket;
    asio::ip::udp::endpoint udpRemoteEndpoint;
    int udpMode{0};

    std::thread rxThread;
    mutable std::recursive_mutex rxThreadMutex;
    // Serializes concurrent socket/OpenSSL reads & writes and udpRemoteEndpoint updates.
    mutable std::mutex ioMutex;

    int remotePort{0};
    std::atomic<bool> active{false};
    bool isHttps{false};
    std::string protocol;
    std::string remoteHost;

    ATConnection() = default;
    ~ATConnection();

    void StopRxThread();
    void Reset();
};

}  // namespace Hardware
