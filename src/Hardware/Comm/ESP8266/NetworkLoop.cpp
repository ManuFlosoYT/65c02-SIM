#include "Hardware/Comm/ESP8266/NetworkLoop.h"

namespace Hardware {

NetworkLoop::NetworkLoop(IESPModemSink& espRef)
    : socketManager(espRef),
      httpClient(espRef),
      pingService(espRef) {
    socketManager.SetHttpClient(&httpClient);
    httpClient.SetSocketManager(&socketManager);
}

NetworkLoop::~NetworkLoop() {
    Reset();
}

void NetworkLoop::Reset() {
    pingService.Reset();
    httpClient.Reset();
    socketManager.Reset();
}

void NetworkLoop::ConnectTCP(int linkId, std::string_view host, int port) {
    socketManager.ConnectTCP(linkId, host, port);
}

void NetworkLoop::ConnectUDP(int linkId, std::string_view host, int port, int localPort, int mode) {
    socketManager.ConnectUDP(linkId, host, port, localPort, mode);
}

void NetworkLoop::ConnectSSL(int linkId, std::string_view host, int port) {
    socketManager.ConnectSSL(linkId, host, port);
}

void NetworkLoop::DisconnectLink(int linkId) {
    socketManager.DisconnectLink(linkId);
}

void NetworkLoop::DisconnectAll() {
    socketManager.DisconnectAll();
}

void NetworkLoop::SendDataOnLink(int linkId, std::string_view data) {
    socketManager.SendDataOnLink(linkId, data);
}

void NetworkLoop::StartServer(int port) {
    socketManager.StartServer(port);
}

void NetworkLoop::StopServer() {
    socketManager.StopServer();
}

void NetworkLoop::StartPing(std::string_view host) {
    pingService.StartPing(host);
}

void NetworkLoop::StartHttpClientRequest(int opt, int contentType, std::string_view url,
                                         std::string_view host, std::string_view path,
                                         std::string_view postData) {
    httpClient.StartHttpClientRequest(opt, contentType, url, host, path, postData);
}

int NetworkLoop::FindFreeLinkId() const {
    return socketManager.FindFreeLinkId();
}

bool NetworkLoop::IsAnyConnectionActive() const {
    return socketManager.IsAnyConnectionActive();
}

bool NetworkLoop::IsConnectionActive(int linkId) const {
    return socketManager.IsConnectionActive(linkId);
}

const ATConnection& NetworkLoop::GetConnection(int linkId) const {
    return socketManager.GetConnection(linkId);
}

bool NetworkLoop::GetConnectionStatus(int linkId, std::string& outProtocol, std::string& outHost, int& outPort) const {
    return socketManager.GetConnectionStatus(linkId, outProtocol, outHost, outPort);
}

std::string NetworkLoop::GetLocalIP() {
    return socketManager.GetLocalIP();
}

}  // namespace Hardware
