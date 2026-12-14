#include "Frontend/GUI/MIDI/MIDICompilerPipeline.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"
#include "Frontend/Control/SessionController.h"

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
    Control::AppState& /*state*/,
    bool /*isNtsc*/,
    bool /*microDosSid*/,
    std::vector<std::uint8_t>& /*outBinary*/,
    std::string& /*outSavedPath*/) {

    session.SetStatusLog("MIDI ROM compilation is not supported in WebAssembly builds.");
    return false;
}

bool MIDICompilerPipeline::HandleCompileAndRunROM(
    MIDIProjectSession& session,
    MIDIAudioEngine& /*audioEngine*/,
    Control::SessionController& /*appSession*/) {

    session.SetStatusLog("MIDI ROM compilation is not supported in WebAssembly builds.");
    return false;
}

} // namespace GUI::MIDI
