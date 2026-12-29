#include "Frontend/UpdateChecker.h"

#include <httplib.h>
#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <thread>

#include "Frontend/Platform/PlatformUtils.h"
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
        const LatestReleaseInfo info = FetchLatestRelease();
        if (info.tag.empty()) {
            return;
        }

        const Version current = Version::Parse(currentVersion);
        const Version latest = Version::Parse(info.tag);

        std::scoped_lock lock(session->mutex);
        if (!session->cancelled && callback) {
            callback(latest > current, info.tag, info.assetSha256);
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

UpdateChecker::LatestReleaseInfo UpdateChecker::FetchLatestRelease() {
    LatestReleaseInfo info;
    httplib::Client cli("https://api.github.com");
    cli.set_connection_timeout(5);
    cli.set_read_timeout(5);

    const httplib::Headers headers = {{"User-Agent", "65c02-SIM-UpdateChecker"},
                                      {"Accept", "application/vnd.github.v3+json"}};
    auto res = cli.Get("/repos/ManuFlosoYT/65c02-SIM/releases/latest", headers);

    if (res && res->status == 200) {
        try {
            auto jsonResponse = nlohmann::json::parse(res->body);
            if (jsonResponse.contains("tag_name") && jsonResponse["tag_name"].is_string()) {
                info.tag = jsonResponse["tag_name"].get<std::string>();
            }
            if (jsonResponse.contains("assets") && jsonResponse["assets"].is_array()) {
                const std::string expectedName = Frontend::Platform::AppendExecutableExtension("SIM_65C02");
                for (const auto& asset : jsonResponse["assets"]) {
                    if (!asset.is_object() || !asset.contains("name") || !asset["name"].is_string() ||
                        asset["name"].get<std::string>() != expectedName) {
                        continue;
                    }
                    if (asset.contains("digest") && asset["digest"].is_string()) {
                        const std::string digest = asset["digest"].get<std::string>();
                        constexpr std::string_view kPrefix = "sha256:";
                        if (digest.size() == kPrefix.size() + 64 && digest.starts_with(kPrefix)) {
                            std::string hex = digest.substr(kPrefix.size());
                            const bool allHex = std::ranges::all_of(hex, [](char c) {
                                return std::isxdigit(static_cast<unsigned char>(c)) != 0;
                            });
                            if (allHex) {
                                std::ranges::transform(hex, hex.begin(), [](char c) {
                                    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                                });
                                info.assetSha256 = std::move(hex);
                            }
                        }
                    }
                    break;
                }
            }
        } catch (const std::exception& exception) {
            Core::Logger::Error("Failed to parse update json: {}", exception.what());
        }
    }

    return info;
}

}  // namespace Frontend
