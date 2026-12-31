#pragma once

#include <imgui.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include "Frontend/GUI/MIDI/MIDIAudioEngine.h"
#include "Frontend/GUI/MIDI/MIDIPresetRepository.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/PianoRollController.h"

namespace Backend {
class IEmulatorBackend;
}

namespace Control {
struct IDEState;
class RomCartridgeController;
}

namespace GUI {

class MIDIWorkspacePanel {
public:
    MIDIWorkspacePanel();

    void Draw(Backend::IEmulatorBackend* backend, Control::IDEState& ide, float uiScale,
              Control::RomCartridgeController& romCartridge, ImVec2 workPos, ImVec2 workSize,
              float topSectionHeight, ImGuiWindowFlags flags);

    void OpenFile(Backend::IEmulatorBackend* backend, Control::IDEState& ide, const std::string& filePath);

    [[nodiscard]] bool IsAudioActive() const noexcept;

private:
    void EnsureInitialized(Backend::IEmulatorBackend* backend);
    void DrawTopRowModeAndFileBar(Backend::IEmulatorBackend* backend, Control::IDEState& ide);
    void DrawSecondRowTransportAndPipelineBar(Backend::IEmulatorBackend* backend, Control::IDEState& ide,
                                              float uiScale, Control::RomCartridgeController& romCartridge);
    void DrawTrackListPanel(Backend::IEmulatorBackend* backend, float uiScale, float width, float height);
    void DrawTrackInspectorPanel(Backend::IEmulatorBackend* backend, float uiScale, float width, float height);
    void DrawPianoRollToolbar(Backend::IEmulatorBackend* backend, float uiScale);
    void DrawInteractivePianoRollAndVelocity(Backend::IEmulatorBackend* backend, float uiScale);
    void HandleKeyboardShortcuts(Backend::IEmulatorBackend* backend);

    bool initialized_ = false;
    MIDI::MIDIProjectSession session_;
    MIDI::MIDIAudioEngine audioEngine_;
    MIDI::PianoRollController pianoRollController_;
    MIDI::MIDIPresetRepository presetRepository_;

    std::array<char, 128> trackNameBuf_{};
    std::size_t lastSyncedTrackIdx_ = std::numeric_limits<std::size_t>::max();
    std::uint64_t lastSyncedRevision_ = 0;
};

}  // namespace GUI
