#include "Frontend/UpdateChecker.h"

#include <httplib.h>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <thread>

#include "Hardware/Core/Logger.h"

namespace Frontend {

namespace {

struct CheckSession {
    std::mutex mutex;
    bool cancelled = false;
};

std::mutex& GetSessionMutex() {
    static std::mutex m;
    return m;
}

std::shared_ptr<CheckSession>& GetActiveSession() {
    static std::shared_ptr<CheckSession> session;
    return session;
}

}  // namespace

void UpdateChecker::CheckForUpdates(const std::string& currentVersion, const UpdateCallback& callback) {
    auto session = std::make_shared<CheckSession>();
    {
        std::scoped_lock lock(GetSessionMutex());
        if (GetActiveSession()) {
            std::scoped_lock activeLock(GetActiveSession()->mutex);
            GetActiveSession()->cancelled = true;
        }
        GetActiveSession() = session;
    }

    std::thread([currentVersion, callback, session]() {
        const std::string latestTag = FetchLatestReleaseTag();
        if (latestTag.empty()) {
            return;
        }

        const Version current = Version::Parse(currentVersion);
        const Version latest = Version::Parse(latestTag);

        std::scoped_lock lock(session->mutex);
        if (!session->cancelled && callback) {
            callback(latest > current, latestTag);
        }
    }).detach();
}

void UpdateChecker::Cancel() {
    std::shared_ptr<CheckSession> session;
    {
        std::scoped_lock lock(GetSessionMutex());
        session = std::move(GetActiveSession());
    }
    if (session) {
        std::scoped_lock sessionLock(session->mutex);
        session->cancelled = true;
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
