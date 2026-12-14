#include "Frontend/MediaExporter.h"

#include <span>

MediaExporter::MediaExporter() = default;
MediaExporter::~MediaExporter() = default;

bool MediaExporter::Initialize(const std::string& /*filename*/,
                               int /*rawW*/, int /*rawH*/,
                               int /*processedW*/, int /*processedH*/,
                               const AudioParams& /*audioParams*/,
                               Control::RecordingType /*type*/,
                               Control::VideoFormat /*format*/,
                               Control::AudioFormat /*audioFormat*/,
                               bool /*recordRaw*/,
                               bool /*recordProcessed*/) {
    return false;
}

void MediaExporter::PushFrames(uint32_t /*texRaw*/, uint32_t /*texProcessed*/, bool /*emulationPaused*/) {}
void MediaExporter::PushAudio(std::span<const int16_t> /*samples*/) {}
void MediaExporter::WorkerLoop() {}
void MediaExporter::Finalize() {}
