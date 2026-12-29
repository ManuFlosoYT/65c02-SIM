#include "Frontend/Control/SDKDownloader.h"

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

#include "Hardware/Core/Logger.h"
#include "Hardware/Core/SHA256.h"

namespace Control {

namespace {

constexpr std::string_view kRepoBaseUrl = "https://github.com/ManuFlosoYT/65c02-SIM";

struct CancelSession {
    std::atomic<bool> cancelled{false};
};

struct DownloaderState {
    std::mutex mutex;
    SDKDownloadStatus status;
    std::shared_ptr<CancelSession> downloadSession;
    std::shared_ptr<CancelSession> sha256Session;
    std::string fetchedSha256;
    bool sha256FetchFinished = false;
};

DownloaderState& GetState() {
    static DownloaderState state;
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

std::string ExtractCleanReleaseTag(std::string_view projectVersion) {
    std::string_view v = TrimWhitespace(projectVersion);
    if (!v.empty() && (v.front() == 'v' || v.front() == 'V')) {
        v.remove_prefix(1);
    }

    size_t len = 0;
    while (len < v.size() && (std::isdigit(static_cast<unsigned char>(v[len])) != 0 || v[len] == '.')) {
        ++len;
    }
    std::string_view core = v.substr(0, len);
    while (!core.empty() && core.back() == '.') {
        core.remove_suffix(1);
    }
    if (core.empty() || core.find('.') == std::string_view::npos || core.find("..") != std::string_view::npos ||
        core.front() == '.') {
        return {};
    }
    if (core == "0.0" || core == "0.0.0") {
        return {};
    }
    return "v" + std::string(core);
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

SDKReleaseMetadata SDKDownloader::BuildReleaseMetadata(std::string_view projectVersion,
                                                       std::string_view embeddedExpectedSha256) {
    SDKReleaseMetadata meta;
    meta.filename = "SDK.zip";
    meta.tag = ExtractCleanReleaseTag(projectVersion);
    if (!meta.tag.empty()) {
        meta.releasePageUrl = std::string(kRepoBaseUrl) + "/releases/tag/" + meta.tag;
        meta.downloadUrl = std::string(kRepoBaseUrl) + "/releases/download/" + meta.tag + "/" + meta.filename;
    } else {
        meta.releasePageUrl = std::string(kRepoBaseUrl) + "/releases/latest";
        meta.downloadUrl = std::string(kRepoBaseUrl) + "/releases/latest/download/" + meta.filename;
    }
    meta.sha256Url = meta.downloadUrl + ".sha256";
    meta.expectedSha256 = ToLowerAscii(TrimWhitespace(embeddedExpectedSha256));
    return meta;
}

void SDKDownloader::FetchExpectedSha256Async(const std::string& sha256Url) {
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

            const httplib::Headers headers = {{"User-Agent", "65c02-SIM-SDKDownloader"}};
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

std::string SDKDownloader::GetFetchedSha256() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    return state.fetchedSha256;
}

bool SDKDownloader::IsSha256FetchFinished() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    return state.sha256FetchFinished;
}

void SDKDownloader::StartDownload(const std::string& downloadUrl,
                                  const std::string& expectedSha256,
                                  const std::filesystem::path& destZipPath) {
    auto session = std::make_shared<CancelSession>();
    {
        auto& state = GetState();
        std::scoped_lock lock(state.mutex);
        if (state.downloadSession) {
            state.downloadSession->cancelled.store(true, std::memory_order_release);
        }
        state.downloadSession = session;
        state.status = SDKDownloadStatus{.active = true};
    }

    std::thread([downloadUrl, expectedSha256, destZipPath, session]() {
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

        std::error_code ec;
        if (destZipPath.has_parent_path()) {
            std::filesystem::create_directories(destZipPath.parent_path(), ec);
        }

        const std::filesystem::path tmpPath = destZipPath.string() + ".tmp";
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            failWith("Failed to create temporary file for download.");
            return;
        }

        httplib::Client cli(origin);
        cli.set_follow_location(true);
        cli.set_connection_timeout(15);
        cli.set_read_timeout(60);

        const httplib::Headers headers = {{"User-Agent", "65c02-SIM-SDKDownloader"}};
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
            RemoveFileQuietly(tmpPath);
            return;
        }
        if (!res) {
            RemoveFileQuietly(tmpPath);
            failWith("Network request failed while downloading SDK.zip.");
            return;
        }
        if (res->status != 200) {
            RemoveFileQuietly(tmpPath);
            failWith("Download failed with HTTP status " + std::to_string(res->status) + ".");
            return;
        }
        if (!ofs) {
            RemoveFileQuietly(tmpPath);
            failWith("Failed writing downloaded SDK.zip to disk.");
            return;
        }

        std::string effectiveExpected = ToLowerAscii(TrimWhitespace(expectedSha256));
        if (effectiveExpected.empty()) {
            effectiveExpected = GetFetchedSha256();
        }
        if (!effectiveExpected.empty()) {
            std::ifstream ifs(tmpPath, std::ios::binary);
            if (!ifs.is_open()) {
                RemoveFileQuietly(tmpPath);
                failWith("Failed to read downloaded file for SHA-256 verification.");
                return;
            }
            const std::string bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            ifs.close();
            const std::string actualHash = ToLowerAscii(Hardware::SHA256::HashHex(bytes));
            if (actualHash != effectiveExpected) {
                RemoveFileQuietly(tmpPath);
                failWith("SHA-256 mismatch (expected " + effectiveExpected + ", got " + actualHash + ")");
                return;
            }
        }

        std::filesystem::rename(tmpPath, destZipPath, ec);
        if (ec) {
            RemoveFileQuietly(tmpPath);
            failWith("Failed to finalize SDK.zip: " + ec.message());
            return;
        }

        Core::Logger::Info("SDKDownloader: Downloaded SDK.zip to {}", destZipPath.string());
        auto& state = GetState();
        std::scoped_lock lock(state.mutex);
        if (!session->cancelled.load(std::memory_order_acquire) && state.downloadSession == session) {
            state.status.active = false;
            state.status.progress = 1.0F;
            state.status.finished = true;
            state.status.success = true;
            state.status.error.clear();
        }
    }).detach();
}

SDKDownloadStatus SDKDownloader::GetStatus() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    return state.status;
}

void SDKDownloader::ResetStatus() {
    auto& state = GetState();
    std::scoped_lock lock(state.mutex);
    state.status = SDKDownloadStatus{};
}

void SDKDownloader::Cancel() {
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
