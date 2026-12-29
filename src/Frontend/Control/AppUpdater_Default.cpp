#include "Frontend/Control/AppUpdater.h"

#include <httplib.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/SHA256.h"

namespace Control {

namespace {

constexpr std::string_view kRepoBaseUrl = "https://github.com/ManuFlosoYT/65c02-SIM";

struct CancelSession {
    std::atomic<bool> cancelled{false};
};

struct UpdaterState {
    std::mutex mutex;
    AppDownloadStatus status;
    std::shared_ptr<CancelSession> downloadSession;
    std::shared_ptr<CancelSession> sha256Session;
    std::string fetchedSha256;
    bool sha256FetchFinished = false;
};

UpdaterState& GetState() {
    static UpdaterState state;
    return state;
}

std::string ToLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string_view TrimWhitespace(std::string_view input) {
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.front())) != 0) {
        input.remove_prefix(1);
    }
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back())) != 0) {
        input.remove_suffix(1);
    }
    return input;
}

bool SplitUrl(std::string_view url, std::string& outOrigin, std::string& outPath) {
    const size_t schemePos = url.find("://");
    if (schemePos == std::string_view::npos) {
        return false;
    }
    const size_t pathPos = url.find('/', schemePos + 3);
    if (pathPos == std::string_view::npos) {
        outOrigin = std::string(url);
        outPath = "/";
    } else {
        outOrigin = std::string(url.substr(0, pathPos));
        outPath = std::string(url.substr(pathPos));
    }
    return true;
}

std::string ParseSha256Hex(std::string_view body) {
    size_t runStart = 0;
    size_t runLen = 0;
    for (size_t i = 0; i < body.size(); ++i) {
        if (std::isxdigit(static_cast<unsigned char>(body[i])) != 0) {
            if (runLen == 0) {
                runStart = i;
            }
            ++runLen;
            if (runLen == 64) {
                return ToLowerAscii(body.substr(runStart, 64));
            }
        } else {
            runLen = 0;
        }
    }
    return {};
}

void RemoveFileQuietly(const std::filesystem::path& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

}  // namespace

AppReleaseMetadata AppUpdater::BuildReleaseMetadata(std::string_view latestTag,
                                                    std::string_view apiSha256) {
    AppReleaseMetadata meta;
    meta.filename = Frontend::Platform::AppendExecutableExtension("SIM_65C02");
    meta.tag = std::string(TrimWhitespace(latestTag));
    if (!meta.tag.empty()) {
        meta.releasePageUrl = std::string(kRepoBaseUrl) + "/releases/tag/" + meta.tag;
        meta.downloadUrl = std::string(kRepoBaseUrl) + "/releases/download/" + meta.tag + "/" + meta.filename;
    } else {
        meta.releasePageUrl = std::string(kRepoBaseUrl) + "/releases/latest";
        meta.downloadUrl = std::string(kRepoBaseUrl) + "/releases/latest/download/" + meta.filename;
    }
    meta.sha256Url = meta.downloadUrl + ".sha256";
    meta.expectedSha256 = ToLowerAscii(TrimWhitespace(apiSha256));
    return meta;
}

void AppUpdater::FetchExpectedSha256Async(const std::string& sha256Url) {
    auto session = std::make_shared<CancelSession>();
    {
        auto& state = GetState();
        std::scoped_lock lock(state.mutex);
        if (state.sha256Session) {
            state.sha256Session->cancelled.store(true, std::memory_order_release);
        }
        state.sha256Session = session;
        state.fetchedSha256.clear();
        state.sha256FetchFinished = false;
    }

    std::thread([sha256Url, session]() {
        std::string parsedHash;
        std::string origin;
        std::string path;
        if (SplitUrl(sha256Url, origin, path)) {
            httplib::Client cli(origin);
            cli.set_follow_location(true);
            cli.set_connection_timeout(10);
            cli.set_read_timeout(15);

            const httplib::Headers headers = {{"User-Agent", "65c02-SIM-AppUpdater"}};
            if (auto res = cli.Get(path, headers); res && res->status == 200) {
                parsedHash = ParseSha256Hex(res->body);
            }
        }

        auto& state = GetState();
        std::scoped_lock lock(state.mutex);
        if (!session->cancelled.load(std::memory_order_acquire) && state.sha256Session == session) {
            state.fetchedSha256 = std::move(parsedHash);
            state.sha256FetchFinished = true;
        }
    }).detach();
}

std::string AppUpdater::GetFetchedSha256() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    return state.fetchedSha256;
}

bool AppUpdater::IsSha256FetchFinished() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    return state.sha256FetchFinished;
}

void AppUpdater::StartDownload(const std::string& downloadUrl,
                               const std::string& expectedSha256,
                               const std::filesystem::path& destPath) {
    auto session = std::make_shared<CancelSession>();
    {
        auto& state = GetState();
        std::scoped_lock lock(state.mutex);
        if (state.downloadSession) {
            state.downloadSession->cancelled.store(true, std::memory_order_release);
        }
        state.downloadSession = session;
        state.status = AppDownloadStatus{.active = true};
    }

    std::thread([downloadUrl, expectedSha256, destPath, session]() {
        auto failWith = [&session](std::string message) {
            auto& state = GetState();
            std::scoped_lock lock(state.mutex);
            if (!session->cancelled.load(std::memory_order_acquire) && state.downloadSession == session) {
                state.status.active = false;
                state.status.finished = true;
                state.status.success = false;
                state.status.error = std::move(message);
            }
        };

        std::string origin;
        std::string path;
        if (!SplitUrl(downloadUrl, origin, path)) {
            failWith("Invalid download URL.");
            return;
        }
        if (destPath.empty()) {
            failWith("Invalid destination path.");
            return;
        }

        std::error_code ec;
        if (destPath.has_parent_path()) {
            std::filesystem::create_directories(destPath.parent_path(), ec);
        }

        std::ofstream ofs(destPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            failWith("Failed to create temporary file for update download.");
            return;
        }

        httplib::Client cli(origin);
        cli.set_follow_location(true);
        cli.set_connection_timeout(15);
        cli.set_read_timeout(120);

        const httplib::Headers headers = {{"User-Agent", "65c02-SIM-AppUpdater"}};
        const auto receiver = [&ofs, &session](const char* data, size_t dataLength) -> bool {
            if (session->cancelled.load(std::memory_order_acquire)) {
                return false;
            }
            ofs.write(data, static_cast<std::streamsize>(dataLength));
            return ofs.good();
        };
        const auto progress = [&session](size_t current, size_t total) -> bool {
            if (session->cancelled.load(std::memory_order_acquire)) {
                return false;
            }
            if (total > 0) {
                const float ratio = std::clamp(static_cast<float>(current) / static_cast<float>(total), 0.0F, 1.0F);
                auto& state = GetState();
                std::scoped_lock lock(state.mutex);
                if (state.downloadSession == session) {
                    state.status.progress = ratio;
                }
            }
            return true;
        };

        const auto res = cli.Get(path, headers, receiver, progress);
        ofs.close();

        if (session->cancelled.load(std::memory_order_acquire)) {
            RemoveFileQuietly(destPath);
            return;
        }
        if (!res) {
            RemoveFileQuietly(destPath);
            failWith("Network request failed while downloading update.");
            return;
        }
        if (res->status != 200) {
            RemoveFileQuietly(destPath);
            failWith("Download failed with HTTP status " + std::to_string(res->status) + ".");
            return;
        }
        if (!ofs) {
            RemoveFileQuietly(destPath);
            failWith("Failed writing downloaded update to disk.");
            return;
        }

        // Refuse to accept an unverified executable.
        std::string effectiveExpected = ToLowerAscii(TrimWhitespace(expectedSha256));
        if (effectiveExpected.empty()) {
            effectiveExpected = GetFetchedSha256();
        }
        if (effectiveExpected.empty()) {
            RemoveFileQuietly(destPath);
            failWith(
                "Cannot verify binary integrity: expected SHA-256 hash is unavailable. "
                "Please download manually from the Download Page.");
            return;
        }

        std::ifstream ifs(destPath, std::ios::binary);
        if (!ifs.is_open()) {
            RemoveFileQuietly(destPath);
            failWith("Failed to read downloaded file for SHA-256 verification.");
            return;
        }
        const std::string bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();
        const std::string actualHash = ToLowerAscii(Hardware::SHA256::HashHex(bytes));
        if (actualHash != effectiveExpected) {
            RemoveFileQuietly(destPath);
            failWith("SHA-256 mismatch (expected " + effectiveExpected + ", got " + actualHash + ")");
            return;
        }

        Core::Logger::Info("AppUpdater: Downloaded and verified update at {}", destPath.string());
        auto& state = GetState();
        std::scoped_lock lock(state.mutex);
        if (!session->cancelled.load(std::memory_order_acquire) && state.downloadSession == session) {
            state.status.active = false;
            state.status.progress = 1.0F;
            state.status.finished = true;
            state.status.success = true;
            state.status.downloadedPath = destPath;
            state.status.error.clear();
        }
    }).detach();
}

AppDownloadStatus AppUpdater::GetStatus() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    return state.status;
}

void AppUpdater::ResetStatus() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    state.status = AppDownloadStatus{};
}

void AppUpdater::Cancel() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    if (state.downloadSession) {
        state.downloadSession->cancelled.store(true, std::memory_order_release);
        state.downloadSession.reset();
    }
    if (state.sha256Session) {
        state.sha256Session->cancelled.store(true, std::memory_order_release);
        state.sha256Session.reset();
    }
    state.status.active = false;
}

}  // namespace Control
