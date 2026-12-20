#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

namespace Hardware {

class ATSocketManager;
class IESPModemSink;

class ATHttpClient {
public:
    explicit ATHttpClient(IESPModemSink& esp);
    ~ATHttpClient();

    ATHttpClient(const ATHttpClient&) = delete;
    ATHttpClient& operator=(const ATHttpClient&) = delete;
    ATHttpClient(ATHttpClient&&) = delete;
    ATHttpClient& operator=(ATHttpClient&&) = delete;

    void Reset();
    void SetSocketManager(ATSocketManager* manager) noexcept { socketManager = manager; }

    [[nodiscard]] static bool SupportsTLS() noexcept;

    void StartHttpClientRequest(int opt, int contentType, std::string_view url,
                                std::string_view host, std::string_view path,
                                std::string_view postData);

    void StartHttpsRequest(int linkId, std::string_view host, int port, std::string_view requestData);

    static bool ParseUrlComponents(const std::string& url, std::string& scheme, std::string& host, int& port,
                                   std::string& path);

private:
    void PerformHttpClientRequest(int opt, int contentType, std::string url,
                                  std::string host, std::string path,
                                  std::string postData);
    void PerformHttpsRequest(int linkId, std::string host, int port, std::string requestData);

    IESPModemSink& esp;
    ATSocketManager* socketManager{nullptr};
    std::thread httpClientThread;
    std::thread httpsThread;
    std::atomic<bool> cancelRequested{false};
};

}  // namespace Hardware
