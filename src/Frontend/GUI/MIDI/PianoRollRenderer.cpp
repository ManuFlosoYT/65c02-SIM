#include "Frontend/GUI/MIDI/PianoRollRenderer.h"
#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDISoundBank.h"
#include "Frontend/GUI/MIDI/PianoRollController.h"
#include "Frontend/GUI/Style/Style.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>

namespace GUI::MIDI {

namespace {

constexpr ImU32 SID_CULLED_COLOR = IM_COL32(185, 70, 70, 165);

[[nodiscard]] ImVec4 GetRoleBadgeColor(MIDITrackRole role) {
    switch (role) {
        case MIDITrackRole::Melody:
            return ImVec4(0.98F, 0.78F, 0.18F, 1.0F);
        case MIDITrackRole::Bass:
            return ImVec4(0.31F, 0.76F, 0.97F, 1.0F);
        case MIDITrackRole::Percussion:
            return ImVec4(0.94F, 0.38F, 0.57F, 1.0F);
        case MIDITrackRole::Harmony:
        case MIDITrackRole::Auto:
        default:
            return ImVec4(0.55F, 0.65F, 0.78F, 1.0F);
    }
}

void RenderGridAndNotes(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                        const MIDIProjectSession& session, std::size_t selectedTrackIndex, const MIDITrack& activeTrack,
                        MIDITrackRole activeRole, double playheadBeats, double startBeatVis, double endBeatVis) {
    const MIDIProject& project = session.GetProject();
    const float scale = layout.uiScale;
    const float rowHeight = controller.GetRowHeight();
    const double snapBeats = controller.GetSnapBeats();
    const float pixelsPerBeat = controller.GetPixelsPerBeat();
    const double visWinStart = startBeatVis - 1.0;
    const double visWinEnd = endBeatVis + 1.0;

    dl->PushClipRect(layout.gridMin, layout.gridMax, true);
    for (int pitch = PIANO_ROLL_MIN_PITCH; pitch <= PIANO_ROLL_MAX_PITCH; ++pitch) {
        const float y0 = controller.PitchToScreenY(pitch, layout);
        const float y1 = y0 + rowHeight;
        if (y1 < layout.gridMin.y || y0 > layout.gridMax.y) {
            continue;
        }
        const bool black = PianoRollController::IsBlackKey(pitch);
        const ImU32 rowBg = black ? IM_COL32(13, 16, 23, 255) : IM_COL32(20, 24, 34, 255);
        dl->AddRectFilled(ImVec2(layout.gridMin.x, y0), ImVec2(layout.gridMax.x, y1), rowBg);
        const ImU32 lineCol = (pitch % 12 == 0) ? IM_COL32(60, 75, 100, 200) : IM_COL32(32, 38, 52, 160);
        dl->AddLine(ImVec2(layout.gridMin.x, y1), ImVec2(layout.gridMax.x, y1), lineCol);
    }

    const double gridStep =
        (snapBeats > 0.0 && pixelsPerBeat * static_cast<float>(snapBeats) >= 10.0F) ? snapBeats : 1.0;

    for (double beat = std::max(0.0, startBeatVis); beat <= endBeatVis; beat += gridStep) {
        const float x = controller.BeatToScreenX(beat, layout);
        if (x < layout.gridMin.x || x > layout.gridMax.x) {
            continue;
        }
        const double nearestInt = std::round(beat);
        const bool isBeatLine = std::abs(beat - nearestInt) < 1e-4;
        const bool isBarLine = isBeatLine && (static_cast<int>(nearestInt) % project.timeSigNumerator == 0);
        const ImU32 vCol = isBarLine    ? IM_COL32(85, 105, 140, 220)
                           : isBeatLine ? IM_COL32(48, 58, 78, 180)
                                        : IM_COL32(30, 36, 48, 120);
        dl->AddLine(ImVec2(x, layout.gridMin.y), ImVec2(x, layout.gridMax.y), vCol);
    }

    if (controller.GetShowGhostNotes()) {
        for (std::size_t tIdx = 0; tIdx < project.tracks.size(); ++tIdx) {
            if (tIdx == selectedTrackIndex) {
                continue;
            }
            const auto& other = project.tracks.at(tIdx);
            if (other.muted) {
                continue;
            }
            const auto& sortedOther = session.GetSortedTrackNotes(tIdx);
            const auto startIt = std::lower_bound(sortedOther.prefixMaxEndBeat.begin(),
                                                  sortedOther.prefixMaxEndBeat.end(), visWinStart);
            for (auto pos = static_cast<std::size_t>(startIt - sortedOther.prefixMaxEndBeat.begin());
                 pos < sortedOther.indices.size(); ++pos) {
                const auto& note = other.notes.at(sortedOther.indices.at(pos));
                if (note.startBeat > visWinEnd) {
                    break;
                }
                const float x0 = controller.BeatToScreenX(note.startBeat, layout);
                const float x1 =
                    std::max(x0 + (4.0F * scale), controller.BeatToScreenX(note.startBeat + note.durationBeats, layout));
                const float y0 = controller.PitchToScreenY(note.pitch, layout) + (2.0F * scale);
                const float y1 = y0 + rowHeight - (4.0F * scale);
                if (x1 < layout.gridMin.x || x0 > layout.gridMax.x || y1 < layout.gridMin.y || y0 > layout.gridMax.y) {
                    continue;
                }
                dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(120, 140, 175, 55), 2.0F * scale);
            }
        }
    }

    const auto& sortedActive = session.GetSortedTrackNotes(selectedTrackIndex);
    const auto activeStartIt = std::lower_bound(sortedActive.prefixMaxEndBeat.begin(),
                                                sortedActive.prefixMaxEndBeat.end(), visWinStart);
    for (auto pos = static_cast<std::size_t>(activeStartIt - sortedActive.prefixMaxEndBeat.begin());
         pos < sortedActive.indices.size(); ++pos) {
        const auto& note = activeTrack.notes.at(sortedActive.indices.at(pos));
        if (note.startBeat > visWinEnd) {
            break;
        }
        const float x0 = controller.BeatToScreenX(note.startBeat, layout);
        const float x1 =
            std::max(x0 + (6.0F * scale), controller.BeatToScreenX(note.startBeat + note.durationBeats, layout));
        const float y0 = controller.PitchToScreenY(note.pitch, layout) + (1.0F * scale);
        const float y1 = y0 + rowHeight - (2.0F * scale);
        if (x1 < layout.gridMin.x || x0 > layout.gridMax.x || y1 < layout.gridMin.y || y0 > layout.gridMax.y) {
            continue;
        }

        ImU32 fillCol = Theme::WithAlpha(Theme::SidVoiceColors.at(0), 230U);
        if (controller.GetColorBySidVoice()) {
            if (note.assignedSidVoice >= 0 &&
                note.assignedSidVoice < static_cast<int>(Hardware::SidConstants::kMaxVoices)) {
                fillCol = Theme::WithAlpha(
                    Theme::SidVoiceColors.at(static_cast<std::size_t>(note.assignedSidVoice)), 230U);
            } else {
                fillCol = SID_CULLED_COLOR;
            }
        } else {
            fillCol = ImColor(GetRoleBadgeColor(activeRole));
        }

        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), fillCol, 3.0F * scale);

        const ImU32 borderCol = note.selected              ? IM_COL32(255, 255, 255, 255)
                                : activeTrack.isMainTrack ? IM_COL32(255, 215, 64, 220)
                                                          : IM_COL32(15, 20, 28, 220);
        dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), borderCol, 3.0F * scale, 0,
                    note.selected ? 2.0F * scale : 1.0F * scale);

        if ((x1 - x0) > (26.0F * scale) && rowHeight >= 13.0F) {
            const std::string lbl = (activeTrack.channel == 9)
                                        ? MIDISoundBank::GetPercussionNoteName(note.pitch)
                                        : PianoRollController::PitchToNoteName(note.pitch);
            dl->AddText(ImVec2(x0 + (4.0F * scale), y0 + (1.0F * scale)), IM_COL32(12, 16, 22, 245), lbl.c_str());
        }
    }

    if (controller.GetDragMode() == DragMode::BoxSelect) {
        const ImVec2 start = controller.GetBoxSelectStart();
        const ImVec2 end = controller.GetBoxSelectEnd();
        const ImVec2 bMin(std::min(start.x, end.x), std::min(start.y, end.y));
        const ImVec2 bMax(std::max(start.x, end.x), std::max(start.y, end.y));
        dl->AddRectFilled(bMin, bMax, IM_COL32(79, 195, 247, 45));
        dl->AddRect(bMin, bMax, IM_COL32(79, 195, 247, 210));
    }

    const float playheadX = controller.BeatToScreenX(playheadBeats, layout);
    if (playheadX >= layout.gridMin.x && playheadX <= layout.gridMax.x) {
        dl->AddLine(ImVec2(playheadX, layout.gridMin.y), ImVec2(playheadX, layout.gridMax.y),
                    IM_COL32(16, 235, 160, 240), 2.0F * scale);
    }
    dl->PopClipRect();
}

void RenderRuler(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                 const MIDIProject& project, float playheadX, double startBeatVis, double endBeatVis) {
    const float scale = layout.uiScale;
    dl->PushClipRect(layout.rulerMin, layout.rulerMax, true);
    dl->AddRectFilled(layout.rulerMin, layout.rulerMax, ImColor(Theme::Surface));
    for (int beatInt = static_cast<int>(std::max(0.0, startBeatVis)); beatInt <= static_cast<int>(endBeatVis);
         ++beatInt) {
        const float x = controller.BeatToScreenX(static_cast<double>(beatInt), layout);
        if (x < layout.rulerMin.x || x > layout.rulerMax.x) {
            continue;
        }
        const bool isBar = (beatInt % project.timeSigNumerator == 0);
        dl->AddLine(ImVec2(x, isBar ? layout.rulerMin.y : layout.rulerMin.y + (12.0F * scale)),
                    ImVec2(x, layout.rulerMax.y), IM_COL32(120, 140, 170, 200));
        if (isBar) {
            const int barNum = (beatInt / project.timeSigNumerator) + 1;
            const std::string barTxt = std::format("Bar {}", barNum);
            dl->AddText(ImVec2(x + (4.0F * scale), layout.rulerMin.y + (3.0F * scale)), ImColor(Theme::TextMain),
                        barTxt.c_str());
        }
    }
    if (playheadX >= layout.rulerMin.x && playheadX <= layout.rulerMax.x) {
        dl->AddTriangleFilled(ImVec2(playheadX - (6.0F * scale), layout.rulerMin.y + (2.0F * scale)),
                              ImVec2(playheadX + (6.0F * scale), layout.rulerMin.y + (2.0F * scale)),
                              ImVec2(playheadX, layout.rulerMax.y - (1.0F * scale)), IM_COL32(16, 235, 160, 255));
    }
    dl->PopClipRect();
}

void RenderKeyboard(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                    const MIDITrack& activeTrack) {
    const float scale = layout.uiScale;
    const float rowHeight = controller.GetRowHeight();
    const int lastAuditioned = controller.GetLastAuditionedPitch();

    dl->PushClipRect(layout.keysMin, layout.keysMax, true);
    for (int pitch = PIANO_ROLL_MIN_PITCH; pitch <= PIANO_ROLL_MAX_PITCH; ++pitch) {
        const float y0 = controller.PitchToScreenY(pitch, layout);
        const float y1 = y0 + rowHeight;
        if (y1 < layout.keysMin.y || y0 > layout.keysMax.y) {
            continue;
        }
        const bool black = PianoRollController::IsBlackKey(pitch);
        const bool isAuditioned = (lastAuditioned == pitch);
        const ImU32 keyBg = isAuditioned ? IM_COL32(16, 185, 129, 255)
                            : black      ? IM_COL32(28, 32, 44, 255)
                                         : IM_COL32(215, 222, 235, 255);
        const ImU32 txtCol = (black || isAuditioned) ? IM_COL32(235, 240, 250, 255) : IM_COL32(20, 25, 35, 255);
        dl->AddRectFilled(ImVec2(layout.keysMin.x, y0), ImVec2(layout.keysMax.x, y1 - (1.0F * scale)), keyBg);

        if (activeTrack.channel == 9) {
            const std::string drumName = std::format("{} {}", pitch, MIDISoundBank::GetPercussionNoteName(pitch));
            dl->AddText(ImVec2(layout.keysMin.x + (3.0F * scale), y0 + (1.0F * scale)), txtCol, drumName.c_str());
        } else if (pitch % 12 == 0 || isAuditioned) {
            const std::string noteName = PianoRollController::PitchToNoteName(pitch);
            dl->AddText(ImVec2(layout.keysMin.x + (6.0F * scale), y0 + (1.0F * scale)), txtCol, noteName.c_str());
        }
    }
    dl->PopClipRect();
}

void RenderVelocityLane(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                        const MIDIProjectSession& session, std::size_t selectedTrackIndex,
                        const MIDITrack& activeTrack, float playheadX, double startBeatVis, double endBeatVis) {
    const float scale = layout.uiScale;
    dl->AddRectFilled(layout.velLabelMin, layout.velLabelMax, ImColor(Theme::Surface));
    dl->AddText(ImVec2(layout.velLabelMin.x + (6.0F * scale), layout.velLabelMin.y + (8.0F * scale)),
                ImColor(Theme::AccentPrimary), "VELOCITY");
    dl->AddText(ImVec2(layout.velLabelMin.x + (6.0F * scale), layout.velLabelMin.y + (24.0F * scale)),
                ImColor(Theme::TextSecondary), "Sustain/");
    dl->AddText(ImVec2(layout.velLabelMin.x + (6.0F * scale), layout.velLabelMin.y + (38.0F * scale)),
                ImColor(Theme::TextSecondary), "Cutoff");

    dl->PushClipRect(layout.velMin, layout.velMax, true);
    dl->AddRectFilled(layout.velMin, layout.velMax, IM_COL32(12, 15, 22, 255));
    dl->AddLine(layout.velMin, ImVec2(layout.velMax.x, layout.velMin.y), ImColor(Theme::BorderSubtle), 1.5F * scale);
    const double visWinStart = startBeatVis - 1.0;
    const double visWinEnd = endBeatVis + 1.0;
    const auto& sortedActive = session.GetSortedTrackNotes(selectedTrackIndex);
    const auto startIt = std::lower_bound(
        sortedActive.indices.begin(), sortedActive.indices.end(), visWinStart,
        [&activeTrack](std::size_t noteIdx, double val) { return activeTrack.notes.at(noteIdx).startBeat < val; });
    for (auto it = startIt; it != sortedActive.indices.end(); ++it) {
        const auto& note = activeTrack.notes.at(*it);
        if (note.startBeat > visWinEnd) {
            break;
        }
        const float x = controller.BeatToScreenX(note.startBeat, layout);
        if (x < layout.velMin.x - (10.0F * scale) || x > layout.velMax.x + (10.0F * scale)) {
            continue;
        }
        const float ratio = std::clamp(static_cast<float>(note.velocity) / 127.0F, 0.05F, 1.0F);
        const float barH = ratio * (layout.velocityHeight - (10.0F * scale));
        const ImVec2 b0(x, layout.velMax.y - barH);
        const ImVec2 b1(x + (6.0F * scale), layout.velMax.y - (2.0F * scale));
        const ImU32 barCol = note.selected ? IM_COL32(255, 230, 90, 255) : IM_COL32(16, 185, 129, 220);
        dl->AddRectFilled(b0, b1, barCol, 2.0F * scale);
    }
    if (playheadX >= layout.velMin.x && playheadX <= layout.velMax.x) {
        dl->AddLine(ImVec2(playheadX, layout.velMin.y), ImVec2(playheadX, layout.velMax.y),
                    IM_COL32(16, 235, 160, 200), 1.5F * scale);
    }
    dl->PopClipRect();
}

} // namespace

void RenderPianoRoll(ImDrawList* dl, const PianoRollController& controller, const PianoRollLayout& layout,
                     const MIDIProjectSession& session, double playheadBeats) {
    const MIDIProject& project = session.GetProject();
    if (dl == nullptr || project.tracks.empty()) {
        return;
    }
    const std::size_t safeIdx =
        session.GetSelectedTrackIndex() < project.tracks.size() ? session.GetSelectedTrackIndex() : 0U;
    const auto& activeTrack = project.tracks.at(safeIdx);
    const MIDITrackRole activeRole = session.GetEffectiveTrackRole(safeIdx);

    dl->AddRectFilled(layout.canvasOrigin,
                      ImVec2(layout.canvasOrigin.x + layout.keyboardWidth,
                             layout.canvasOrigin.y + layout.rulerHeight),
                      ImColor(Theme::Surface));
    dl->AddText(ImVec2(layout.canvasOrigin.x + (8.0F * layout.uiScale),
                       layout.canvasOrigin.y + (4.0F * layout.uiScale)),
                ImColor(Theme::TextSecondary), activeTrack.channel == 9 ? "DRUMS" : "KEYS");

    const double startBeatVis = std::floor(controller.ScreenXToBeat(layout.gridMin.x, layout));
    const double endBeatVis = std::ceil(controller.ScreenXToBeat(layout.gridMax.x, layout)) + 1.0;
    const float playheadX = controller.BeatToScreenX(playheadBeats, layout);

    RenderGridAndNotes(dl, controller, layout, session, safeIdx, activeTrack, activeRole, playheadBeats, startBeatVis,
                       endBeatVis);
    RenderRuler(dl, controller, layout, project, playheadX, startBeatVis, endBeatVis);
    RenderKeyboard(dl, controller, layout, activeTrack);
    RenderVelocityLane(dl, controller, layout, session, safeIdx, activeTrack, playheadX, startBeatVis, endBeatVis);

    if (const auto& tip = controller.GetPendingTooltip(); tip.has_value()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(tip->c_str());
        ImGui::EndTooltip();
    }
}

} // namespace GUI::MIDI
