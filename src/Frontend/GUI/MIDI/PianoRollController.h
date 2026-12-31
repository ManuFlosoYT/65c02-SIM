#pragma once

#include <imgui.h>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include "Frontend/GUI/MIDI/MIDIFile.h"
#include "Hardware/Audio/SID.h"

namespace GUI::MIDI {

class MIDIProjectSession;

inline constexpr int PIANO_ROLL_MIN_PITCH = 12;
inline constexpr int PIANO_ROLL_MAX_PITCH = 107;
inline constexpr int PIANO_ROLL_NUM_PITCHES = PIANO_ROLL_MAX_PITCH - PIANO_ROLL_MIN_PITCH + 1;

inline constexpr float PIANO_ROLL_KEYBOARD_WIDTH = 72.0F;
inline constexpr float PIANO_ROLL_RULER_HEIGHT = 22.0F;
inline constexpr float PIANO_ROLL_VELOCITY_HEIGHT = 68.0F;

enum class DragMode : std::uint8_t {
    None = 0,
    CreateNote,
    MoveNote,
    ResizeNote,
    BoxSelect,
    ScrubTimeline,
    VelocityEdit,
    PianoKeyAudition
};

struct PianoRollLayout {
    ImVec2 canvasOrigin{0.0F, 0.0F};
    ImVec2 avail{0.0F, 0.0F};
    float uiScale = 1.0F;
    float keyboardWidth = PIANO_ROLL_KEYBOARD_WIDTH;
    float rulerHeight = PIANO_ROLL_RULER_HEIGHT;
    float velocityHeight = PIANO_ROLL_VELOCITY_HEIGHT;
    float gridWidth = 50.0F;
    float gridHeight = 50.0F;
    float maxScrollY = 0.0F;

    ImVec2 rulerMin{0.0F, 0.0F};
    ImVec2 rulerMax{0.0F, 0.0F};
    ImVec2 keysMin{0.0F, 0.0F};
    ImVec2 keysMax{0.0F, 0.0F};
    ImVec2 gridMin{0.0F, 0.0F};
    ImVec2 gridMax{0.0F, 0.0F};
    ImVec2 velLabelMin{0.0F, 0.0F};
    ImVec2 velLabelMax{0.0F, 0.0F};
    ImVec2 velMin{0.0F, 0.0F};
    ImVec2 velMax{0.0F, 0.0F};

    [[nodiscard]] static PianoRollLayout Compute(ImVec2 origin, ImVec2 available, float rowHeight,
                                                 float uiScale = 1.0F) noexcept;
};

struct PianoRollAudioCallbacks {
    std::function<void(double beats)> setPlayheadBeats;
    std::function<void(int channel, int program, int pitch, int velocity,
                       std::uint8_t customWaveOverride, MIDITrackRole role)> triggerAuditionNote;
    std::function<void()> releaseAuditionNote;
};

class PianoRollController {
public:
    PianoRollController() = default;

    void ResetInitialScroll() noexcept { initialScrollSet_ = false; }
    void EnsureInitialScroll(const MIDITrack& activeTrack, float gridHeight);
    void ClampScroll(float maxScrollY);

    void HandleWheelAndPan(const PianoRollLayout& layout, bool canvasHovered, const ImGuiIO& io);
    void HandleInteraction(const PianoRollLayout& layout, MIDIProjectSession& session,
                           Hardware::SIDModel chipModel, const PianoRollAudioCallbacks& audioCallbacks,
                           bool canvasHovered);

    [[nodiscard]] double ScreenXToBeat(float x, const PianoRollLayout& layout) const;
    [[nodiscard]] float BeatToScreenX(double beat, const PianoRollLayout& layout) const;
    [[nodiscard]] int ScreenYToPitch(float y, const PianoRollLayout& layout) const;
    [[nodiscard]] float PitchToScreenY(int pitch, const PianoRollLayout& layout) const;

    [[nodiscard]] static double SnapBeatValue(double beat, double snapBeats);
    [[nodiscard]] static double FloorSnapBeatValue(double beat, double snapBeats);
    [[nodiscard]] static std::string PitchToNoteName(int pitch);
    [[nodiscard]] static bool IsBlackKey(int pitch) noexcept;

    void ZoomHorizontal(float delta) noexcept;
    void ZoomVertical(float delta) noexcept;

    [[nodiscard]] float GetPixelsPerBeat() const noexcept { return pixelsPerBeat_; }
    [[nodiscard]] float GetRowHeight() const noexcept { return rowHeight_; }
    [[nodiscard]] double GetSnapBeats() const noexcept { return snapBeats_; }
    void SetSnapBeats(double snap) noexcept { snapBeats_ = snap; }

    [[nodiscard]] bool GetShowGhostNotes() const noexcept { return showGhostNotes_; }
    void SetShowGhostNotes(bool show) noexcept { showGhostNotes_ = show; }

    [[nodiscard]] bool GetColorBySidVoice() const noexcept { return colorBySidVoice_; }
    void SetColorBySidVoice(bool colorByVoice) noexcept { colorBySidVoice_ = colorByVoice; }

    [[nodiscard]] const std::optional<std::string>& GetPendingTooltip() const noexcept { return pendingTooltip_; }

    [[nodiscard]] DragMode GetDragMode() const noexcept { return dragMode_; }
    [[nodiscard]] int GetLastAuditionedPitch() const noexcept { return lastAuditionedPitch_; }
    [[nodiscard]] ImVec2 GetBoxSelectStart() const noexcept { return boxSelectStart_; }
    [[nodiscard]] ImVec2 GetBoxSelectEnd() const noexcept { return boxSelectEnd_; }

private:
    [[nodiscard]] std::size_t FindHitNoteIndex(const MIDITrack& track, const PianoRollLayout& layout, float mouseX,
                                               int clickPitch, bool& outRightEdge) const;
    void BeginLeftMouseAction(const PianoRollLayout& layout, MIDIProjectSession& session,
                              Hardware::SIDModel chipModel, const PianoRollAudioCallbacks& audioCallbacks,
                              MIDITrack& activeTrack, MIDITrackRole activeRole, const ImGuiIO& io,
                              const ImVec2& mousePos);
    void UpdateActiveDrag(const PianoRollLayout& layout, const PianoRollAudioCallbacks& audioCallbacks,
                          MIDITrack& activeTrack, MIDITrackRole activeRole, const ImVec2& mousePos);
    void FinishDrag(MIDIProjectSession& session, Hardware::SIDModel chipModel,
                    const PianoRollAudioCallbacks& audioCallbacks);

    float pixelsPerBeat_ = 80.0F;
    float rowHeight_ = 16.0F;
    double snapBeats_ = 0.25;
    double defaultNoteDurationBeats_ = 0.5;
    bool showGhostNotes_ = true;
    bool colorBySidVoice_ = true;
    float scrollX_ = 0.0F;
    float scrollY_ = 560.0F;
    bool initialScrollSet_ = false;

    DragMode dragMode_ = DragMode::None;
    std::uint32_t activeNoteId_ = 0;
    double dragStartBeat_ = 0.0;
    double noteOrigStartBeat_ = 0.0;
    int lastAuditionedPitch_ = -1;
    ImVec2 boxSelectStart_{0.0F, 0.0F};
    ImVec2 boxSelectEnd_{0.0F, 0.0F};
    std::optional<std::string> pendingTooltip_;
};

} // namespace GUI::MIDI
