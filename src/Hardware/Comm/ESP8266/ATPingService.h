#pragma once

#include <atomic>
#include <string>
#include <string_view>
#include <thread>

namespace Hardware {

class IESPModemSink;

class ATPingService {
public:
    explicit ATPingService(IESPModemSink& esp);
    ~ATPingService();

    ATPingService(const ATPingService&) = delete;
    ATPingService& operator=(const ATPingService&) = delete;
    ATPingService(ATPingService&&) = delete;
    ATPingService& operator=(ATPingService&&) = delete;

    void Reset();
    void StartPing(std::string_view host);
    void StopPing();

private:
    void PingTask(std::string host);

    IESPModemSink& esp;
    std::thread pingThread;
    std::atomic<bool> stopPing{false};
};

}  // namespace Hardware
