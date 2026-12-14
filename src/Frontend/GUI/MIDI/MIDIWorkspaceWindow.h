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
#include "Frontend/GUI/MIDI/PianoRollRenderer.h"

namespace Control {
struct AppState;
class SessionController;
}

namespace GUI {

class MIDIWorkspacePanel {
public:
    MIDIWorkspacePanel();

    void Draw(Control::AppState& state, Control::SessionController& session, ImVec2 workPos, ImVec2 workSize,
              float topSectionHeight, ImGuiWindowFlags windowFlags);

    void OpenFile(Control::AppState& state, const std::string& filePath);

    [[nodiscard]] bool IsAudioActive() const noexcept;

private:
    void EnsureInitialized(Control::AppState& state);
    void DrawTopRowModeAndFileBar(Control::AppState& state);
    void DrawSecondRowTransportAndPipelineBar(Control::AppState& state, Control::SessionController& session);
    void DrawTrackListPanel(Control::AppState& state, float width, float height);
    void DrawTrackInspectorPanel(Control::AppState& state, float width, float height);
    void DrawPianoRollToolbar(Control::AppState& state);
    void DrawInteractivePianoRollAndVelocity(Control::AppState& state);
    void HandleKeyboardShortcuts(Control::AppState& state);

    bool initialized_ = false;
    MIDI::MIDIProjectSession session_;
    MIDI::MIDIAudioEngine audioEngine_;
    MIDI::PianoRollController pianoRollController_;
    MIDI::PianoRollRenderer pianoRollRenderer_;
    MIDI::MIDIPresetRepository presetRepository_;

    std::array<char, 128> trackNameBuf_{};
    std::size_t lastSyncedTrackIdx_ = std::numeric_limits<std::size_t>::max();
    std::uint64_t lastSyncedRevision_ = 0;
};

}  // namespace GUI
