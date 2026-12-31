#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/SymbolTable.h"

namespace Control {

inline constexpr int kDefaultSidSampleRate = Hardware::SidConstants::kDefaultSampleRate;

struct ROMState {
    std::string bin;
    bool loaded = false;
    SymbolTable symbols;
    std::vector<uint8_t> data;
};

struct ScriptState {
    std::string path;
    bool loaded = false;
    bool showConsole = false;
};

enum class RecordingType : std::uint8_t {
    Audio = 0,
    Video = 1,
    SIDWindow = 2
};

enum class VideoFormat : std::uint8_t { MKV, MP4 };
enum class AudioFormat : std::uint8_t { WAV, FLAC, OPUS };

struct RecordingSettings {
    RecordingType type = RecordingType::Audio;
    VideoFormat format = VideoFormat::MKV;
    AudioFormat audioFormat = AudioFormat::WAV;
    bool recordRaw = true;
    bool recordProcessed = true;
};

struct MediaExportConfig {
    std::string filename;
    int rawWidth = 0;
    int rawHeight = 0;
    int processedWidth = 0;
    int processedHeight = 0;
    int sampleRate = kDefaultSidSampleRate;
    int channels = 1;
    int bitDepth = 16;
    RecordingType type = RecordingType::Audio;
    VideoFormat format = VideoFormat::MKV;
    AudioFormat audioFormat = AudioFormat::WAV;
    bool recordRaw = true;
    bool recordProcessed = true;
};

struct EmulationState {
    int instructionsPerFrame = Hardware::kDefaultCpuClockHz;
    bool gpuEnabled = false;
    bool espEnabled = false;
    bool sdEnabled = false;
    bool cycleAccurate = true;
    bool forceLoadSaveState = false;
    bool autoReload = true;
    bool sdLatencyEnabled = false;
    bool ramPowerOnPattern = false;
    bool sidPhaseTrigger = true;
    bool sidADSRWarning = false;
    bool vramPixelInspector = false;
    bool ignoreMissingSdk = false;
    bool ignoreOutdatedSdk = false;
    bool isRecordingVideo = false;
    std::string recordingVideoPath;
    RecordingSettings recordingSettings;

    [[nodiscard]] constexpr bool PersistentSettingsEqual(const EmulationState& other) const noexcept {
        return cycleAccurate == other.cycleAccurate &&
               forceLoadSaveState == other.forceLoadSaveState &&
               autoReload == other.autoReload &&
               sdLatencyEnabled == other.sdLatencyEnabled &&
               ramPowerOnPattern == other.ramPowerOnPattern &&
               sidPhaseTrigger == other.sidPhaseTrigger &&
               sidADSRWarning == other.sidADSRWarning &&
               vramPixelInspector == other.vramPixelInspector &&
               ignoreMissingSdk == other.ignoreMissingSdk &&
               ignoreOutdatedSdk == other.ignoreOutdatedSdk;
    }
};

}  // namespace Control
