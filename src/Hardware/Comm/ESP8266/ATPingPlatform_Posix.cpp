#include "Hardware/Comm/ESP8266/ATPingPlatform.h"

#include <atomic>
#include <cstdio>
#include <optional>
#include <string>

namespace Hardware::Comm::Platform {

std::optional<std::string> ExecutePing(const std::string& host, const std::atomic<bool>& stopPing) {
    std::string command = "ping -c 1 -W 2 " + host;
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        return std::nullopt;
    }

    char buffer[128];
    std::string result;
    while (!feof(pipe)) {
        if (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
            result += buffer;
        }
        if (stopPing.load()) {
            pclose(pipe);
            return std::nullopt;
        }
    }
    pclose(pipe);

    return ParsePingOutput(result);
}

}  // namespace Hardware::Comm::Platform
