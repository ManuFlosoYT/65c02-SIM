#include "Frontend/FFmpegEncoder.h"

#include <span>

#include "Hardware/Core/Logger.h"

struct FFmpegEncoder::CliState {};

FFmpegEncoder::FFmpegEncoder() = default;

FFmpegEncoder::~FFmpegEncoder() = default;

bool FFmpegEncoder::IsAvailable() noexcept {
    return false;
}

bool FFmpegEncoder::Initialize(const Control::MediaExportConfig& /*config*/) {
    Core::Logger::Error("MediaExporter: FFmpeg support is disabled in this build.");
    return false;
}

void FFmpegEncoder::ProcessVideoFrame(const VideoFrameData& /*vData*/) {}
void FFmpegEncoder::ProcessAudioData(std::span<const int16_t> /*aData*/) {}
void FFmpegEncoder::Finalize() {}
