#include "Frontend/FFmpegEncoder.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "Hardware/Core/Logger.h"

namespace {

bool WriteAll(int fd, const uint8_t* data, size_t size) {
    size_t written = 0;
    while (written < size) {
        const ssize_t n = ::write(fd, data + written, size - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        written += static_cast<size_t>(n);
    }
    return true;
}

bool SetCloexec(int fd, bool enabled) {
    const int flags = ::fcntl(fd, F_GETFD);
    if (flags < 0) {
        return false;
    }
    const int newFlags = enabled ? (flags | FD_CLOEXEC) : (flags & ~FD_CLOEXEC);
    return ::fcntl(fd, F_SETFD, newFlags) == 0;
}

bool CreatePipePair(std::array<int, 2>& fds) {
    if (::pipe(fds.data()) != 0) {
        return false;
    }
    if (!SetCloexec(fds[0], false) || !SetCloexec(fds[1], true)) {
        ::close(fds[0]);
        ::close(fds[1]);
        fds = {-1, -1};
        return false;
    }
    return true;
}

void CloseFdIfOpen(int& fd) {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}

std::string ProbeEncoderListing() {
    FILE* pipe = ::popen("ffmpeg -hide_banner -encoders 2>/dev/null", "r");
    if (pipe == nullptr) {
        return {};
    }
    std::string output;
    std::array<char, 4096> buf{};
    while (const size_t n = std::fread(buf.data(), 1, buf.size(), pipe)) {
        output.append(buf.data(), n);
    }
    ::pclose(pipe);
    return output;
}

bool HasEncoderInListing(std::string_view listing, std::string_view target) {
    bool pastSeparator = false;
    size_t lineStart = 0;
    while (lineStart < listing.size()) {
        const size_t lineEnd = listing.find('\n', lineStart);
        const std::string_view line = (lineEnd == std::string_view::npos)
                                          ? listing.substr(lineStart)
                                          : listing.substr(lineStart, lineEnd - lineStart);
        lineStart = (lineEnd == std::string_view::npos) ? listing.size() : lineEnd + 1;

        if (!pastSeparator) {
            if (line.find("------") != std::string_view::npos) {
                pastSeparator = true;
            }
            continue;
        }

        const size_t firstNonSpace = line.find_first_not_of(' ');
        if (firstNonSpace == std::string_view::npos) {
            continue;
        }
        const size_t afterFlags = line.find(' ', firstNonSpace);
        if (afterFlags == std::string_view::npos) {
            continue;
        }
        const size_t nameStart = line.find_first_not_of(' ', afterFlags);
        if (nameStart == std::string_view::npos) {
            continue;
        }
        const size_t nameEnd = line.find_first_of(" \t\r", nameStart);
        const std::string_view name = (nameEnd == std::string_view::npos)
                                          ? line.substr(nameStart)
                                          : line.substr(nameStart, nameEnd - nameStart);
        if (name == target) {
            return true;
        }
    }
    return false;
}

std::string SelectCliVideoEncoder(bool isMp4) {
    const std::string listing = ProbeEncoderListing();
    constexpr std::array<std::string_view, 3> mp4Candidates = {"libx264", "libopenh264", "mpeg4"};
    constexpr std::array<std::string_view, 6> mkvCandidates = {
        "libx264", "libopenh264", "libvpx-vp9", "libvpx", "libsvtav1", "mpeg4"};

    const std::span<const std::string_view> candidates =
        isMp4 ? std::span<const std::string_view>(mp4Candidates)
              : std::span<const std::string_view>(mkvCandidates);
    for (const std::string_view name : candidates) {
        if (HasEncoderInListing(listing, name)) {
            return std::string(name);
        }
    }
    return {};
}

std::vector<uint8_t> NormalizeRgbaFrame(std::span<const uint8_t> src,
                                        int srcW,
                                        int srcH,
                                        int dstW,
                                        int dstH) {
    const size_t dstRowBytes = static_cast<size_t>(dstW) * 4;
    const size_t dstTotal = dstRowBytes * static_cast<size_t>(dstH);
    if (srcW == dstW && srcH == dstH && src.size() >= dstTotal) {
        return {src.begin(), src.begin() + static_cast<std::ptrdiff_t>(dstTotal)};
    }

    std::vector<uint8_t> out(dstTotal, 0);
    const int copyW = std::min(srcW, dstW);
    const int copyH = std::min(srcH, dstH);
    const size_t copyRowBytes = static_cast<size_t>(copyW) * 4;
    const size_t srcRowBytes = static_cast<size_t>(srcW) * 4;
    for (int y = 0; y < copyH; ++y) {
        const size_t srcOff = static_cast<size_t>(y) * srcRowBytes;
        if (srcOff + copyRowBytes > src.size()) {
            break;
        }
        std::memcpy(out.data() + static_cast<size_t>(y) * dstRowBytes, src.data() + srcOff, copyRowBytes);
    }
    return out;
}

bool FfmpegExistsOnPath() {
    const char* pathEnv = std::getenv("PATH");
    if (pathEnv == nullptr || pathEnv[0] == '\0') {
        return false;
    }
    const std::string_view pathView(pathEnv);
    size_t start = 0;
    while (start <= pathView.size()) {
        const size_t sep = pathView.find(':', start);
        const std::string_view dir = (sep == std::string_view::npos)
                                         ? pathView.substr(start)
                                         : pathView.substr(start, sep - start);
        std::string candidate;
        if (dir.empty()) {
            candidate = "./ffmpeg";
        } else {
            candidate = std::string(dir) + "/ffmpeg";
        }
        if (::access(candidate.c_str(), X_OK) == 0) {
            return true;
        }
        if (sep == std::string_view::npos) {
            break;
        }
        start = sep + 1;
    }
    return false;
}

}  // namespace

struct FFmpegEncoder::CliState {
    struct PipeStream {
        int writeFd = -1;
        size_t maxQueuedBytes = 64ULL * 1024ULL * 1024ULL;
        size_t queuedBytes = 0;
        bool closed = false;
        bool failed = false;
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<std::vector<uint8_t>> queue;
        std::thread writer;

        void Start(int fd, size_t maxBytes) {
            writeFd = fd;
            maxQueuedBytes = maxBytes;
            writer = std::thread([this]() {
                while (true) {
                    std::vector<uint8_t> chunk;
                    {
                        std::unique_lock lock(mutex);
                        cv.wait(lock, [this]() { return !queue.empty() || closed || failed; });
                        if (queue.empty()) {
                            break;
                        }
                        chunk = std::move(queue.front());
                        queue.pop_front();
                        queuedBytes -= chunk.size();
                        cv.notify_all();
                    }
                    if (!WriteAll(writeFd, chunk.data(), chunk.size())) {
                        std::scoped_lock lock(mutex);
                        failed = true;
                        queue.clear();
                        queuedBytes = 0;
                        cv.notify_all();
                        break;
                    }
                }
                CloseFdIfOpen(writeFd);
            });
        }

        void Push(std::vector<uint8_t>&& bytes) {
            if (bytes.empty()) {
                return;
            }
            std::unique_lock lock(mutex);
            cv.wait(lock, [this, sz = bytes.size()]() {
                return closed || failed || queue.empty() || (queuedBytes + sz <= maxQueuedBytes);
            });
            if (closed || failed) {
                return;
            }
            queuedBytes += bytes.size();
            queue.push_back(std::move(bytes));
            cv.notify_one();
        }

        void Stop() {
            {
                std::scoped_lock lock(mutex);
                closed = true;
                cv.notify_all();
            }
            if (writer.joinable()) {
                writer.join();
            }
            CloseFdIfOpen(writeFd);
        }
    };

    pid_t pid = -1;
    PipeStream rawVideo;
    PipeStream processedVideo;
    PipeStream audio;
};

FFmpegEncoder::FFmpegEncoder() = default;

FFmpegEncoder::~FFmpegEncoder() {
    Finalize();
}

bool FFmpegEncoder::IsAvailable() noexcept {
    static std::once_flag once;
    static bool available = false;
    std::call_once(once, []() { available = FfmpegExistsOnPath(); });
    return available;
}

bool FFmpegEncoder::Initialize(const Control::MediaExportConfig& config) {
    Finalize();

    if (!IsAvailable()) {
        Core::Logger::Error("MediaExporter: ffmpeg executable not found on PATH.");
        return false;
    }

    std::signal(SIGPIPE, SIG_IGN);

    this->rawWidth = config.rawWidth;
    this->rawHeight = config.rawHeight;
    this->processedWidth = config.processedWidth;
    this->processedHeight = config.processedHeight;
    this->audioFormat = config.audioFormat;
    this->isMp4 = (config.format == Control::VideoFormat::MP4);
    this->shouldRecordRaw = (config.type != Control::RecordingType::Audio) && config.recordRaw;
    this->shouldRecordProcessed = (config.type != Control::RecordingType::Audio) && config.recordProcessed;

    std::string videoEncoder;
    if (shouldRecordRaw || shouldRecordProcessed) {
        videoEncoder = SelectCliVideoEncoder(isMp4);
        if (videoEncoder.empty()) {
            Core::Logger::Error("MediaExporter: No supported CLI video encoder found.");
            return false;
        }
        Core::Logger::Info("MediaExporter: Using CLI video encoder '{}'", videoEncoder);
    }

    std::array<int, 2> rawPipe = {-1, -1};
    std::array<int, 2> procPipe = {-1, -1};
    std::array<int, 2> audioPipe = {-1, -1};

    auto closeAllPipes = [&]() {
        CloseFdIfOpen(rawPipe[0]);
        CloseFdIfOpen(rawPipe[1]);
        CloseFdIfOpen(procPipe[0]);
        CloseFdIfOpen(procPipe[1]);
        CloseFdIfOpen(audioPipe[0]);
        CloseFdIfOpen(audioPipe[1]);
    };

    if (shouldRecordRaw && !CreatePipePair(rawPipe)) {
        Core::Logger::Error("MediaExporter: Failed to create raw video pipe.");
        return false;
    }
    if (shouldRecordProcessed && !CreatePipePair(procPipe)) {
        closeAllPipes();
        Core::Logger::Error("MediaExporter: Failed to create processed video pipe.");
        return false;
    }
    if (!CreatePipePair(audioPipe)) {
        closeAllPipes();
        Core::Logger::Error("MediaExporter: Failed to create audio pipe.");
        return false;
    }

    std::vector<std::string> args = {"ffmpeg", "-y", "-hide_banner", "-loglevel", "error"};
    int nextInputIdx = 0;
    int rawInputIdx = -1;
    int procInputIdx = -1;

    if (shouldRecordRaw) {
        rawInputIdx = nextInputIdx++;
        args.insert(args.end(), {
            "-f", "rawvideo",
            "-pix_fmt", "rgba",
            "-s", std::to_string(rawWidth) + "x" + std::to_string(rawHeight),
            "-r", "60",
            "-i", "pipe:" + std::to_string(rawPipe[0])
        });
    }
    if (shouldRecordProcessed) {
        procInputIdx = nextInputIdx++;
        args.insert(args.end(), {
            "-f", "rawvideo",
            "-pix_fmt", "rgba",
            "-s", std::to_string(processedWidth) + "x" + std::to_string(processedHeight),
            "-r", "60",
            "-i", "pipe:" + std::to_string(procPipe[0])
        });
    }

    const int audioInputIdx = nextInputIdx++;
    args.insert(args.end(), {
        "-f", "s16le",
        "-ar", std::to_string(config.sampleRate),
        "-ac", "2",
        "-i", "pipe:" + std::to_string(audioPipe[0])
    });

    int nextOutVideoIdx = 0;
    if (rawInputIdx >= 0) {
        const int vIdx = nextOutVideoIdx++;
        args.insert(args.end(), {
            "-map", std::to_string(rawInputIdx),
            "-filter:v:" + std::to_string(vIdx), "scale=trunc(iw/2)*2:trunc(ih/2)*2,format=yuv420p",
            "-metadata:s:v:" + std::to_string(vIdx), "title=Raw Video",
            "-disposition:v:" + std::to_string(vIdx), "default"
        });
    }
    if (procInputIdx >= 0) {
        const int vIdx = nextOutVideoIdx++;
        const std::string trackTitle =
            (config.type == Control::RecordingType::SIDWindow) ? "title=SID Viewer" : "title=Processed Video";
        args.insert(args.end(), {
            "-map", std::to_string(procInputIdx),
            "-filter:v:" + std::to_string(vIdx), "scale=trunc(iw/2)*2:trunc(ih/2)*2,format=yuv420p",
            "-metadata:s:v:" + std::to_string(vIdx), trackTitle,
            "-disposition:v:" + std::to_string(vIdx), (rawInputIdx < 0) ? "default" : "0"
        });
    }
    args.insert(args.end(), {"-map", std::to_string(audioInputIdx)});

    if (!videoEncoder.empty()) {
        args.insert(args.end(), {"-c:v", videoEncoder});
        if (videoEncoder == "libx264") {
            args.insert(args.end(), {"-crf", "23", "-preset", "ultrafast", "-tune", "zerolatency"});
        } else {
            args.insert(args.end(), {"-b:v", "4M"});
        }
        args.insert(args.end(), {"-g", "12", "-bf", "0"});
    }

    if (audioFormat == Control::AudioFormat::FLAC) {
        args.insert(args.end(), {"-c:a", "flac", "-compression_level", "5"});
    } else {
        args.insert(args.end(), {"-c:a", "libopus", "-b:a", "320k"});
    }

    const char* containerFmt = "matroska";
    if (config.type == Control::RecordingType::Audio) {
        containerFmt = (audioFormat == Control::AudioFormat::FLAC) ? "flac" : "opus";
    } else if (isMp4) {
        containerFmt = "mp4";
    }
    args.insert(args.end(), {"-f", containerFmt, config.filename});

    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (auto& s : args) {
        argv.push_back(s.data());
    }
    argv.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        closeAllPipes();
        Core::Logger::Error("MediaExporter: fork() failed for ffmpeg.");
        return false;
    }

    if (pid == 0) {
        CloseFdIfOpen(rawPipe[1]);
        CloseFdIfOpen(procPipe[1]);
        CloseFdIfOpen(audioPipe[1]);
        ::execvp("ffmpeg", argv.data());
        ::_exit(127);
    }

    CloseFdIfOpen(rawPipe[0]);
    CloseFdIfOpen(procPipe[0]);
    CloseFdIfOpen(audioPipe[0]);

    cliState = std::make_unique<CliState>();
    cliState->pid = pid;
    if (shouldRecordRaw) {
        cliState->rawVideo.Start(rawPipe[1], 64ULL * 1024ULL * 1024ULL);
        rawPipe[1] = -1;
    }
    if (shouldRecordProcessed) {
        cliState->processedVideo.Start(procPipe[1], 64ULL * 1024ULL * 1024ULL);
        procPipe[1] = -1;
    }
    cliState->audio.Start(audioPipe[1], 4ULL * 1024ULL * 1024ULL);
    audioPipe[1] = -1;

    return true;
}

void FFmpegEncoder::ProcessVideoFrame(const VideoFrameData& vData) {
    if (!cliState) {
        return;
    }
    if (shouldRecordRaw && rawWidth > 0 && rawHeight > 0 && !vData.rawPixels.empty()) {
        cliState->rawVideo.Push(
            NormalizeRgbaFrame(vData.rawPixels, vData.rawW, vData.rawH, rawWidth, rawHeight));
    }
    if (shouldRecordProcessed && processedWidth > 0 && processedHeight > 0 && !vData.processedPixels.empty()) {
        cliState->processedVideo.Push(
            NormalizeRgbaFrame(vData.processedPixels, vData.processedW, vData.processedH, processedWidth, processedHeight));
    }
}

void FFmpegEncoder::ProcessAudioData(std::span<const int16_t> aData) {
    if (!cliState || aData.empty()) {
        return;
    }
    audioS16Scratch.clear();
    audioS16Scratch.reserve(aData.size() * 2);
    for (int16_t sample : aData) {
        audioS16Scratch.push_back(sample);
        audioS16Scratch.push_back(sample);
    }
    const size_t byteCount = audioS16Scratch.size() * sizeof(int16_t);
    std::vector<uint8_t> bytes(byteCount);
    std::memcpy(bytes.data(), audioS16Scratch.data(), byteCount);
    cliState->audio.Push(std::move(bytes));
}

void FFmpegEncoder::Finalize() {
    if (!cliState) {
        return;
    }
    cliState->rawVideo.Stop();
    cliState->processedVideo.Stop();
    cliState->audio.Stop();

    if (cliState->pid > 0) {
        int status = 0;
        while (::waitpid(cliState->pid, &status, 0) < 0 && errno == EINTR) {
        }
    }
    cliState.reset();
}
