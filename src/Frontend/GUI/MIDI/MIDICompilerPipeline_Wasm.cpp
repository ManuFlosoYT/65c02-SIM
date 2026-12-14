#include "Frontend/GUI/MIDI/MIDICompilerPipeline.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"

#include <algorithm>
#include <filesystem>

namespace GUI::MIDI {

std::string MIDICompilerPipeline::SanitizeCleanStem(const std::string& path) {
    std::string stem = std::filesystem::path(path).stem().string();
    std::erase(stem, ' ');
    if (stem.empty()) {
        stem = "ide_preview";
    }
    return stem;
}

bool MIDICompilerPipeline::CompileMIDIProjectToBinary(
    MIDIProjectSession& session,
    Hardware::SIDModel /*chipModel*/,
    bool /*isNtsc*/,
    bool /*microDosSid*/,
    std::vector<std::uint8_t>& /*outBinary*/,
    std::string& /*outSavedPath*/,
    std::string& /*outLog*/) {

    session.SetStatusLog("MIDI ROM compilation is not supported in WebAssembly builds.");
    return false;
}

MIDICompileRunResult MIDICompilerPipeline::HandleCompileAndRunROM(
    MIDIProjectSession& session,
    MIDIAudioEngine& /*audioEngine*/,
    Control::RomCartridgeController& /*romCartridge*/,
    Backend::IEmulatorBackend* /*backend*/) {

    session.SetStatusLog("MIDI ROM compilation is not supported in WebAssembly builds.");
    return {};
}

} // namespace GUI::MIDI
