#include "Hardware/Comm/ESP8266/ATConnection.h"

#include <exception>

namespace Hardware {

ATConnection::~ATConnection() {
    StopRxThread();
}

void ATConnection::StopRxThread() {
    std::thread threadToJoin;
    {
        std::lock_guard<std::recursive_mutex> lock(rxThreadMutex);
        active.store(false, std::memory_order_release);
        threadToJoin = std::move(rxThread);
        std::lock_guard<std::mutex> ioLock(ioMutex);
        try {
            if (tcpSocket) {
                asio::error_code closeErr;
                tcpSocket->shutdown(asio::ip::tcp::socket::shutdown_both, closeErr);
                closeErr = tcpSocket->close(closeErr);
                (void)closeErr;
            }
            if (udpSocket) {
                asio::error_code closeErr;
                closeErr = udpSocket->close(closeErr);
                (void)closeErr;
            }
#ifndef TARGET_WASM
            if (sslStream) {
                asio::error_code closeErr;
                sslStream->lowest_layer().shutdown(asio::ip::tcp::socket::shutdown_both, closeErr);
                closeErr = sslStream->lowest_layer().close(closeErr);
                (void)closeErr;
            }
#endif
        } catch (const std::exception& ex) {
            (void)ex;
        }
    }
    // Join outside ioMutex (and rxThreadMutex when not held by caller) to avoid deadlocks with rxThread.
    if (threadToJoin.joinable()) {
        threadToJoin.join();
    }
    std::lock_guard<std::recursive_mutex> lock(rxThreadMutex);
    std::lock_guard<std::mutex> ioLock(ioMutex);
    if (!active.load(std::memory_order_acquire)) {
        tcpSocket.reset();
        udpSocket.reset();
#ifndef TARGET_WASM
        sslStream.reset();
#endif
    }
}

void ATConnection::Reset() {
    StopRxThread();
    std::lock_guard<std::recursive_mutex> lock(rxThreadMutex);
    std::lock_guard<std::mutex> ioLock(ioMutex);
    udpRemoteEndpoint = {};
    udpMode = 0;
    isHttps = false;
    protocol.clear();
    remoteHost.clear();
    remotePort = 0;
}

}  // namespace Hardware
