#include "Frontend/GUI/MIDI/MIDICompilerPipeline.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"

namespace GUI::MIDI {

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
