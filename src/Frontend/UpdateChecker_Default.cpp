#include "Frontend/UpdateChecker.h"

#include <httplib.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <thread>
#include "Hardware/Core/Logger.h"

namespace Frontend {

namespace {

std::mutex& GetCancelMutex() {
    static std::mutex m;
    return m;
}

std::shared_ptr<std::atomic<bool>>& GetCancelFlag() {
    static std::shared_ptr<std::atomic<bool>> flag;
    return flag;
}

}  // namespace

void UpdateChecker::CheckForUpdates(const std::string& currentVersion, const UpdateCallback& callback) {
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    {
        std::scoped_lock lock(GetCancelMutex());
        if (GetCancelFlag()) {
            GetCancelFlag()->store(true, std::memory_order_release);
        }
        GetCancelFlag() = cancelFlag;
    }

    std::thread([currentVersion, callback, cancelFlag]() {
        std::string latestTag = FetchLatestReleaseTag();
        if (latestTag.empty() || cancelFlag->load(std::memory_order_acquire)) {
            return;
        }

        Version current = Version::Parse(currentVersion);
        Version latest = Version::Parse(latestTag);

        if (!cancelFlag->load(std::memory_order_acquire)) {
            callback(latest > current, latestTag);
        }
    }).detach();
}

void UpdateChecker::Cancel() {
    std::scoped_lock lock(GetCancelMutex());
    if (GetCancelFlag()) {
        GetCancelFlag()->store(true, std::memory_order_release);
        GetCancelFlag().reset();
    }
}

std::string UpdateChecker::FetchLatestReleaseTag() {
    httplib::Client cli("https://api.github.com");
    cli.set_connection_timeout(5);
    cli.set_read_timeout(5);

    const httplib::Headers headers = {{"User-Agent", "65c02-SIM-UpdateChecker"},
                                      {"Accept", "application/vnd.github.v3+json"}};
    auto res = cli.Get("/repos/ManuFlosoYT/65c02-SIM/releases/latest", headers);

    if (res && res->status == 200) {
        try {
            auto jsonResponse = nlohmann::json::parse(res->body);
            if (jsonResponse.contains("tag_name")) {
                return jsonResponse["tag_name"];
            }
        } catch (const std::exception& exception) {
            Core::Logger::Error("Failed to parse update json: {}", exception.what());
        }
    }

    return "";
}

}  // namespace Frontend
