#include "Frontend/Control/ReleaseDownloader.h"

#include <httplib.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "Frontend/FrontendConstants.h"
#include "Hardware/Core/ByteUtils.h"
#include "Hardware/Core/FileUtils.h"
#include "Hardware/Core/Logger.h"
#include "Hardware/Core/SHA256.h"

namespace Control {

bool SplitHttpUrl(std::string_view url, std::string& outOrigin, std::string& outPath) {
    const size_t schemePos = url.find("://");
    if (schemePos == std::string_view::npos) {
        return false;
    }
    const size_t pathPos = url.find('/', schemePos + 3U);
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
        if (Hardware::ByteUtils::IsHexDigit(body[i])) {
            if (runLen == 0U) {
                runStart = i;
            }
            ++runLen;
            if (runLen == 64U) {
                return Hardware::ByteUtils::ToLowerAscii(body.substr(runStart, 64U));
            }
        } else {
            runLen = 0U;
        }
    }
    return {};
}

bool IsValidSha256Hex(std::string_view value) noexcept {
    if (value.size() != 64U) {
        return false;
    }
    for (char c : value) {
        if (!Hardware::ByteUtils::IsHexDigit(c)) {
            return false;
        }
    }
    return true;
}

void RemoveFileQuietly(const std::filesystem::path& path) {
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

ReleaseMetadata BuildGitHubReleaseMetadata(std::string_view tag,
                                           std::string_view filename,
                                           std::string_view expectedSha256) {
    ReleaseMetadata meta;
    meta.filename = std::string(filename);
    meta.tag = std::string(Hardware::ByteUtils::TrimAscii(tag));
    if (!meta.tag.empty()) {
        meta.releasePageUrl = std::string(Frontend::kRepoBaseUrl) + "/releases/tag/" + meta.tag;
        meta.downloadUrl = std::string(Frontend::kRepoBaseUrl) + "/releases/download/" + meta.tag + "/" + meta.filename;
    } else {
        meta.releasePageUrl = std::string(Frontend::kRepoBaseUrl) + "/releases/latest";
        meta.downloadUrl = std::string(Frontend::kRepoBaseUrl) + "/releases/latest/download/" + meta.filename;
    }
    meta.sha256Url = meta.downloadUrl + ".sha256";
    meta.expectedSha256 = Hardware::ByteUtils::ToLowerAscii(Hardware::ByteUtils::TrimAscii(expectedSha256));
    return meta;
}

ReleaseDownloader::ReleaseDownloader(ReleaseDownloadOptions options) : options_(options) {}

void ReleaseDownloader::FetchExpectedSha256Async(const std::string& sha256Url) {
    auto session = std::make_shared<CancelSession>();
    {
        std::scoped_lock lock(mutex_);
        if (sha256Session_) {
            sha256Session_->cancelled.store(true, std::memory_order_release);
        }
        sha256Session_ = session;
        fetchedSha256_.clear();
        sha256FetchFinished_ = false;
    }

    std::thread([this, sha256Url, session]() {
        std::string parsedHash;
        std::string origin;
        std::string path;
        if (SplitHttpUrl(sha256Url, origin, path)) {
            httplib::Client cli(origin);
            cli.set_follow_location(true);
            cli.set_connection_timeout(10);
            cli.set_read_timeout(15);

            const httplib::Headers headers = {{"User-Agent", std::string(options_.userAgent)}};
            if (auto res = cli.Get(path, headers); res && res->status == 200) {
                parsedHash = ParseSha256Hex(res->body);
            }
        }

        std::scoped_lock lock(mutex_);
        if (!session->cancelled.load(std::memory_order_acquire) && sha256Session_ == session) {
            fetchedSha256_ = std::move(parsedHash);
            sha256FetchFinished_ = true;
        }
    }).detach();
}

std::string ReleaseDownloader::GetFetchedSha256() {
    std::scoped_lock lock(mutex_);
    return fetchedSha256_;
}

bool ReleaseDownloader::IsSha256FetchFinished() {
    std::scoped_lock lock(mutex_);
    return sha256FetchFinished_;
}

void ReleaseDownloader::StartDownload(const std::string& downloadUrl,
                                      const std::string& expectedSha256,
                                      const std::filesystem::path& destPath) {
    auto session = std::make_shared<CancelSession>();
    {
        std::scoped_lock lock(mutex_);
        if (downloadSession_) {
            downloadSession_->cancelled.store(true, std::memory_order_release);
        }
        downloadSession_ = session;
        status_ = ReleaseDownloadStatus{.active = true};
    }

    std::thread([this, downloadUrl, expectedSha256, destPath, session]() {
        auto failWith = [this, &session](std::string message) {
            std::scoped_lock lock(mutex_);
            if (!session->cancelled.load(std::memory_order_acquire) && downloadSession_ == session) {
                status_.active = false;
                status_.finished = true;
                status_.success = false;
                status_.error = std::move(message);
            }
        };

        std::string origin;
        std::string path;
        if (!SplitHttpUrl(downloadUrl, origin, path)) {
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

        const std::filesystem::path targetPath =
            options_.useTempFileAndRename ? std::filesystem::path(destPath.string() + ".tmp") : destPath;
        std::ofstream ofs(targetPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            failWith("Failed to create temporary file for download.");
            return;
        }

        httplib::Client cli(origin);
        cli.set_follow_location(true);
        cli.set_connection_timeout(15);
        cli.set_read_timeout(options_.readTimeoutSec);

        const httplib::Headers headers = {{"User-Agent", std::string(options_.userAgent)}};
        const auto receiver = [&ofs, &session](const char* data, size_t dataLength) -> bool {
            if (session->cancelled.load(std::memory_order_acquire)) {
                return false;
            }
            ofs.write(data, static_cast<std::streamsize>(dataLength));
            return ofs.good();
        };
        const auto progress = [this, &session](size_t current, size_t total) -> bool {
            if (session->cancelled.load(std::memory_order_acquire)) {
                return false;
            }
            if (total > 0U) {
                const float ratio = std::clamp(static_cast<float>(current) / static_cast<float>(total), 0.0F, 1.0F);
                std::scoped_lock lock(mutex_);
                if (downloadSession_ == session) {
                    status_.progress = ratio;
                }
            }
            return true;
        };

        const auto res = cli.Get(path, headers, receiver, progress);
        ofs.close();

        if (session->cancelled.load(std::memory_order_acquire)) {
            RemoveFileQuietly(targetPath);
            return;
        }
        if (!res) {
            RemoveFileQuietly(targetPath);
            failWith("Network request failed while downloading " + std::string(options_.artifactLabel) + ".");
            return;
        }
        if (res->status != 200) {
            RemoveFileQuietly(targetPath);
            failWith("Download failed with HTTP status " + std::to_string(res->status) + ".");
            return;
        }
        if (!ofs) {
            RemoveFileQuietly(targetPath);
            failWith("Failed writing downloaded " + std::string(options_.artifactLabel) + " to disk.");
            return;
        }

        std::string effectiveExpected =
            Hardware::ByteUtils::ToLowerAscii(Hardware::ByteUtils::TrimAscii(expectedSha256));
        if (effectiveExpected.empty()) {
            effectiveExpected = GetFetchedSha256();
        }
        if (options_.requireSha256 && effectiveExpected.empty()) {
            RemoveFileQuietly(targetPath);
            failWith(
                "Cannot verify binary integrity: expected SHA-256 hash is unavailable. "
                "Please download manually from the Download Page.");
            return;
        }
        if (!effectiveExpected.empty()) {
            std::string bytes;
            if (!Hardware::FileUtils::ReadTextFile(targetPath, bytes)) {
                RemoveFileQuietly(targetPath);
                failWith("Failed to read downloaded file for SHA-256 verification.");
                return;
            }
            const std::string actualHash = Hardware::ByteUtils::ToLowerAscii(Hardware::SHA256::HashHex(bytes));
            if (actualHash != effectiveExpected) {
                RemoveFileQuietly(targetPath);
                failWith("SHA-256 mismatch (expected " + effectiveExpected + ", got " + actualHash + ")");
                return;
            }
        }

        if (options_.useTempFileAndRename) {
            std::filesystem::rename(targetPath, destPath, ec);
            if (ec) {
                RemoveFileQuietly(targetPath);
                failWith("Failed to finalize " + std::string(options_.artifactLabel) + ": " + ec.message());
                return;
            }
        }

        Core::Logger::Info("{}: Downloaded {} to {}", options_.logTag, options_.artifactLabel, destPath.string());
        std::scoped_lock lock(mutex_);
        if (!session->cancelled.load(std::memory_order_acquire) && downloadSession_ == session) {
            status_.active = false;
            status_.progress = 1.0F;
            status_.finished = true;
            status_.success = true;
            status_.downloadedPath = destPath;
            status_.error.clear();
        }
    }).detach();
}

ReleaseDownloadStatus ReleaseDownloader::GetStatus() {
    std::scoped_lock lock(mutex_);
    return status_;
}

void ReleaseDownloader::ResetStatus() {
    std::scoped_lock lock(mutex_);
    status_ = ReleaseDownloadStatus{};
}

void ReleaseDownloader::Cancel() {
    std::scoped_lock lock(mutex_);
    if (downloadSession_) {
        downloadSession_->cancelled.store(true, std::memory_order_release);
        downloadSession_.reset();
    }
    if (sha256Session_) {
        sha256Session_->cancelled.store(true, std::memory_order_release);
        sha256Session_.reset();
    }
    status_.active = false;
}

}  // namespace Control
