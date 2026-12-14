#include "Frontend/MediaExporter.h"

struct MediaExporter::Impl {};

MediaExporter::MediaExporter() = default;
MediaExporter::~MediaExporter() = default;

bool MediaExporter::IsAvailable() noexcept {
    return false;
}

bool MediaExporter::Initialize(const Control::MediaExportConfig& /*config*/) {
    return false;
}

void MediaExporter::PushFrames(uint32_t /*texRaw*/, uint32_t /*texProcessed*/, bool /*emulationPaused*/) {}
void MediaExporter::PushAudio(std::span<const int16_t> /*samples*/) {}
void MediaExporter::Finalize() {}
