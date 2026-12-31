#include "Hardware/Comm/ESP8266/ATPingPlatform.h"

#include <atomic>
#include <cstdio>
#include <optional>
#include <string>

namespace Hardware::Comm::Platform {

std::optional<std::string> ExecutePing(const std::string& host, const std::atomic<bool>& stopPing) {
    std::string command = "ping -n 1 -w 2000 " + host;
    FILE* pipe = _popen(command.c_str(), "r");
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
            _pclose(pipe);
            return std::nullopt;
        }
    }
    _pclose(pipe);

    return ParsePingOutput(result);
}

}  // namespace Hardware::Comm::Platform
