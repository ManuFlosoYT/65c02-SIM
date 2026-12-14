#pragma once

#include <imgui.h>

namespace GUI::MIDI {

class MIDIProjectSession;
class PianoRollController;
struct PianoRollLayout;

void RenderPianoRoll(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                     const MIDIProjectSession& session, double playheadBeats);

} // namespace GUI::MIDI
