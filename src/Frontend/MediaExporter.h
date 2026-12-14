#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "Frontend/Control/EmulationState.h"

class MediaExporter {
public:
    MediaExporter();
    ~MediaExporter();

    MediaExporter(const MediaExporter&) = delete;
    MediaExporter& operator=(const MediaExporter&) = delete;
    MediaExporter(MediaExporter&&) = delete;
    MediaExporter& operator=(MediaExporter&&) = delete;

    [[nodiscard]] static bool IsAvailable() noexcept;

    bool Initialize(const Control::MediaExportConfig& config);

    void PushFrames(uint32_t texRaw, uint32_t texProcessed, bool emulationPaused);
    void PushAudio(std::span<const int16_t> samples);

    void Finalize();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
