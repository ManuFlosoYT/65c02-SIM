#include "Frontend/FFmpegEncoder.h"

#include <span>

#include "Hardware/Core/Logger.h"

FFmpegEncoder::FFmpegEncoder() = default;

FFmpegEncoder::~FFmpegEncoder() = default;

bool FFmpegEncoder::IsAvailable() noexcept {
    return false;
}

bool FFmpegEncoder::Initialize(const std::string& /*filename*/,
                               int /*rawW*/, int /*rawH*/,
                               int /*processedW*/, int /*processedH*/,
                               const AudioParams& /*audioParams*/,
                               Control::RecordingType /*type*/,
                               Control::VideoFormat /*format*/,
                               Control::AudioFormat /*audioFormat*/,
                               bool /*recordRaw*/,
                               bool /*recordProcessed*/) {
    Core::Logger::Error("MediaExporter: FFmpeg support is disabled in this build.");
    return false;
}

void FFmpegEncoder::ProcessVideoFrame(const VideoFrameData& /*vData*/) {}

void FFmpegEncoder::ProcessAudioData(std::span<const int16_t> /*aData*/) {}

void FFmpegEncoder::Finalize() {}
