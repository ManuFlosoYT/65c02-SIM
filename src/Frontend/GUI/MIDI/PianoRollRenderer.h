#pragma once

#include <imgui.h>
#include <cstddef>
#include "Frontend/GUI/MIDI/MIDIFile.h"

namespace GUI::MIDI {

class PianoRollController;
struct PianoRollLayout;

class PianoRollRenderer {
public:
    static void Render(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                       const MIDIProject& project, std::size_t selectedTrackIndex, double playheadBeats);
};

} // namespace GUI::MIDI
