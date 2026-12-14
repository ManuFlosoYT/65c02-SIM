#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Hardware/Audio/SID.h"

namespace Backend {
class IEmulatorBackend;
}

namespace Control {
class RomCartridgeController;
}

namespace GUI::MIDI {
class MIDIAudioEngine;
class MIDIProjectSession;

struct MIDICompileRunResult {
    bool success = false;
    bool closeIde = false;
    std::string outputLog;
};

class MIDICompilerPipeline {
public:
    static std::string SanitizeCleanStem(const std::string& path);

    static bool CompileMIDIProjectToBinary(
        MIDIProjectSession& session,
        Hardware::SIDModel chipModel,
        bool isNtsc,
        bool microDosSid,
        std::vector<std::uint8_t>& outBinary,
        std::string& outSavedPath,
        std::string& outLog);

    static MIDICompileRunResult HandleCompileAndRunROM(
        MIDIProjectSession& session,
        MIDIAudioEngine& audioEngine,
        Control::RomCartridgeController& romCartridge,
        Backend::IEmulatorBackend* backend);
};

} // namespace GUI::MIDI
