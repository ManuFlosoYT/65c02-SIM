#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "Hardware/Core/ByteUtils.h"

namespace Frontend {

inline constexpr std::string_view kRepoSlug = "ManuFlosoYT/65c02-SIM";
inline constexpr std::string_view kRepoBaseUrl = "https://github.com/ManuFlosoYT/65c02-SIM";
inline constexpr std::string_view kBinaryName = "SIM_65C02";
inline constexpr std::string_view kAppDirName = "65c02-SIM";
inline constexpr std::string_view kSdkZipFilename = "SDK.zip";
inline constexpr std::string_view kFallbackRomPath = "output/rom/room.bin";

inline constexpr std::array<std::string_view, 2> kCartridgeExtensions = {".65c", ".c65"};

[[nodiscard]] inline bool IsCartridgeExtension(std::string_view ext) {
    const std::string lower = Hardware::ByteUtils::ToLowerAscii(ext);
    for (std::string_view candidate : kCartridgeExtensions) {
        if (lower == candidate) {
            return true;
        }
    }
    return false;
}

inline constexpr int kDefaultWindowWidth = 1920;
inline constexpr int kDefaultWindowHeight = 1080;
inline constexpr float kDefaultFontScale = 1.5F;

inline constexpr int kRecordingFps = 60;
inline constexpr double kRecordingFpsD = 60.0;
inline constexpr int kDefaultProcessedWidth = 600;
inline constexpr int kDefaultProcessedHeight = 450;
inline constexpr int kMaxRecordingWidth = 1440;
inline constexpr int kMaxRecordingHeight = 1080;
inline constexpr int kMaxCrtScale = 14;

inline constexpr float kLeftColumnRatio = 0.47F;
inline constexpr float kTopSectionRatio = 0.36F;
inline constexpr float kDesktopReferenceWidth = 1920.0F;
inline constexpr float kDesktopReferenceHeight = 1080.0F;
inline constexpr float kDesktopMinUiScale = 0.45F;
inline constexpr float kDesktopMaxUiScale = 3.0F;
inline constexpr float kDesktopLcdHeightRatio = 0.144F;
inline constexpr float kDesktopMaxTopSectionRatio = 0.48F;

inline constexpr std::array<std::string_view, 6> kLogLevelNames = {
    "trace", "debug", "info", "warn", "error", "off",
};

namespace FFmpegPolicy {

inline constexpr std::array<std::string_view, 6> kMkvVideoEncoders = {
    "libx264", "libopenh264", "libvpx-vp9", "libvpx", "libsvtav1", "mpeg4",
};
inline constexpr std::array<std::string_view, 3> kMp4VideoEncoders = {
    "libx264", "libopenh264", "mpeg4",
};

inline constexpr int kVideoGopSize = 12;
inline constexpr std::string_view kX264Crf = "23";
inline constexpr std::string_view kX264Preset = "ultrafast";
inline constexpr std::string_view kX264Tune = "zerolatency";
inline constexpr int kFallbackVideoBitrate = 4000000;
inline constexpr int kFlacCompressionLevel = 5;
inline constexpr int kOpusBitrate = 320000;
inline constexpr int kFallbackAudioFrameSize = 4608;

inline constexpr std::string_view kTrackRawVideo = "Raw Video";
inline constexpr std::string_view kTrackSidViewer = "SID Viewer";
inline constexpr std::string_view kTrackProcessedVideo = "Processed Video";

inline void ExpandMonoToStereo(std::span<const int16_t> samples, std::vector<int16_t>& out) {
    out.resize(samples.size() * 2U);
    for (size_t i = 0; i < samples.size(); ++i) {
        out[i * 2U] = samples[i];
        out[(i * 2U) + 1U] = samples[i];
    }
}

}  // namespace FFmpegPolicy

}  // namespace Frontend
