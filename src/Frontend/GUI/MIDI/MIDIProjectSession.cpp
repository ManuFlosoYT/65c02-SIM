#include "Frontend/GUI/MIDI/MIDIProjectSession.h"
#include "Frontend/GUI/MIDI/MIDIVoiceAllocator.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

namespace GUI::MIDI {

void MIDIProjectSession::PushUndoState() {
    if (undoStack_.size() >= MAX_UNDO_STATES) {
        undoStack_.erase(undoStack_.begin());
    }
    undoStack_.push_back(project_);
    redoStack_.clear();
}

double MIDIProjectSession::RecomputeAllocation(Hardware::SIDModel chipModel) {
    ++projectRevision_;
    MIDIFile::ComputeVoicePreviewAllocation(project_, chipModel);
    EnsureSortedNotesCached();
    const double totalBeats = std::max(16.0, std::ceil(project_.GetTotalDurationBeats() / 4.0) * 4.0);
    if (onLoopRegionChanged_) {
        onLoopRegionChanged_(0.0, totalBeats);
    }
    return totalBeats;
}

void MIDIProjectSession::PerformUndo(Hardware::SIDModel chipModel) {
    if (undoStack_.empty()) {
        return;
    }
    redoStack_.push_back(project_);
    project_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    if (selectedTrackIndex_ >= project_.tracks.size()) {
        selectedTrackIndex_ = project_.tracks.empty() ? 0 : project_.tracks.size() - 1;
    }
    ++projectRevision_;
    RecomputeAllocation(chipModel);
    statusLog_ = "Undo performed.";
}

void MIDIProjectSession::PerformRedo(Hardware::SIDModel chipModel) {
    if (redoStack_.empty()) {
        return;
    }
    undoStack_.push_back(project_);
    project_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    if (selectedTrackIndex_ >= project_.tracks.size()) {
        selectedTrackIndex_ = project_.tracks.empty() ? 0 : project_.tracks.size() - 1;
    }
    ++projectRevision_;
    RecomputeAllocation(chipModel);
    statusLog_ = "Redo performed.";
}

void MIDIProjectSession::CopySelectedNotes() {
    if (selectedTrackIndex_ >= project_.tracks.size()) {
        return;
    }
    const auto& track = project_.tracks.at(selectedTrackIndex_);
    copiedNotes_.clear();
    double minBeat = 1e9;
    for (const auto& note : track.notes) {
        if (note.selected) {
            copiedNotes_.push_back(note);
            minBeat = std::min(minBeat, note.startBeat);
        }
    }
    if (!copiedNotes_.empty()) {
        for (auto& note : copiedNotes_) {
            note.startBeat -= minBeat;
        }
        statusLog_ = std::format("Copied {} note(s) to clipboard.", copiedNotes_.size());
    }
}

void MIDIProjectSession::PasteNotes(double playheadBeats, Hardware::SIDModel chipModel) {
    if (copiedNotes_.empty() || selectedTrackIndex_ >= project_.tracks.size()) {
        return;
    }
    PushUndoState();
    auto& track = project_.tracks.at(selectedTrackIndex_);
    for (auto& note : track.notes) {
        note.selected = false;
    }
    const double baseBeat = std::max(0.0, playheadBeats);
    for (const auto& src : copiedNotes_) {
        MIDINote pasted = src;
        pasted.id = project_.nextNoteId++;
        pasted.startBeat = std::max(0.0, baseBeat + src.startBeat);
        pasted.selected = true;
        track.notes.push_back(pasted);
    }
    RecomputeAllocation(chipModel);
    statusLog_ = std::format("Pasted {} note(s) at beat {:.2f}.", copiedNotes_.size(), baseBeat);
}

void MIDIProjectSession::DeleteSelectedNotes(Hardware::SIDModel chipModel) {
    if (selectedTrackIndex_ >= project_.tracks.size()) {
        return;
    }
    auto& track = project_.tracks.at(selectedTrackIndex_);
    const bool anySelected = std::ranges::any_of(track.notes, [](const MIDINote& n) { return n.selected; });
    if (!anySelected) {
        return;
    }
    PushUndoState();
    const auto oldCount = track.notes.size();
    std::erase_if(track.notes, [](const MIDINote& n) { return n.selected; });
    const auto removed = oldCount - track.notes.size();
    RecomputeAllocation(chipModel);
    statusLog_ = std::format("Deleted {} selected note(s).", removed);
}

void MIDIProjectSession::AddTrack(Hardware::SIDModel chipModel) {
    PushUndoState();
    MIDITrack newTrack;
    const int nextNum = static_cast<int>(project_.tracks.size()) + 1;
    newTrack.name = std::format("Track {}", nextNum);
    int freeChan = 0;
    for (int candidate = 0; candidate < 16; ++candidate) {
        if (candidate == 9) {
            continue;
        }
        const bool used = std::ranges::any_of(
            project_.tracks, [candidate](const MIDITrack& t) { return t.channel == candidate; });
        if (!used) {
            freeChan = candidate;
            break;
        }
    }
    newTrack.channel = freeChan;
    newTrack.program = 80;
    project_.tracks.push_back(std::move(newTrack));
    selectedTrackIndex_ = project_.tracks.size() - 1;
    ++projectRevision_;
    RecomputeAllocation(chipModel);
}

void MIDIProjectSession::RemoveTrack(Hardware::SIDModel chipModel) {
    if (project_.tracks.size() <= 1) {
        return;
    }
    PushUndoState();
    project_.tracks.erase(project_.tracks.begin() + static_cast<std::ptrdiff_t>(selectedTrackIndex_));
    if (selectedTrackIndex_ >= project_.tracks.size()) {
        selectedTrackIndex_ = project_.tracks.size() - 1;
    }
    ++projectRevision_;
    RecomputeAllocation(chipModel);
}

void MIDIProjectSession::ClearTrackNotes(std::size_t trackIdx, Hardware::SIDModel chipModel) {
    if (trackIdx >= project_.tracks.size()) {
        return;
    }
    auto& trk = project_.tracks.at(trackIdx);
    if (!trk.notes.empty()) {
        PushUndoState();
        trk.notes.clear();
        RecomputeAllocation(chipModel);
        statusLog_ = "Cleared all notes in active track.";
    }
}

void MIDIProjectSession::SetMainTrack(std::size_t trackIdx, Hardware::SIDModel chipModel) {
    PushUndoState();
    if (trackIdx < project_.tracks.size()) {
        auto& track = project_.tracks.at(trackIdx);
        if (track.isMainTrack) {
            track.isMainTrack = false;
            if (track.role == MIDITrackRole::Melody) {
                track.role = MIDITrackRole::Auto;
            }
        } else {
            project_.SetMainTrack(trackIdx);
        }
    }
    RecomputeAllocation(chipModel);
}

void MIDIProjectSession::InitDefaultProject(Hardware::SIDModel chipModel) {
    PushUndoState();
    project_.InitDefaultProject();
    selectedTrackIndex_ = 0;
    ++projectRevision_;
    RecomputeAllocation(chipModel);
    statusLog_ = "Initialized new 3-track SID MIDI project.";
}

void MIDIProjectSession::ApplyLoadedProject(MIDIProject loaded, const std::string& displayName,
                                              Hardware::SIDModel chipModel) {
    PushUndoState();
    project_ = std::move(loaded);
    selectedTrackIndex_ = 0;
    for (std::size_t idx = 0; idx < project_.tracks.size(); ++idx) {
        if (project_.tracks.at(idx).isMainTrack) {
            selectedTrackIndex_ = idx;
            break;
        }
    }
    ++projectRevision_;
    RecomputeAllocation(chipModel);
    statusLog_ = std::format("Loaded '{}' ({} tracks, {:.0f} BPM)",
                             std::filesystem::path(displayName).filename().string(), project_.tracks.size(),
                             project_.bpm);
}

bool MIDIProjectSession::LoadFromFile(const std::string& filePath, Hardware::SIDModel chipModel) {
    MIDIProject loaded;
    std::string err;
    if (MIDIFile::LoadFromFile(filePath, loaded, err)) {
        ApplyLoadedProject(std::move(loaded), filePath, chipModel);
        return true;
    }
    statusLog_ = "Failed to load MIDI: " + err;
    return false;
}

bool MIDIProjectSession::LoadFromBytes(const std::vector<std::uint8_t>& data, const std::string& displayName,
                                       Hardware::SIDModel chipModel) {
    MIDIProject loaded;
    std::string err;
    if (MIDIFile::ParseFromBytes(data, loaded, err)) {
        loaded.filePath = displayName;
        ApplyLoadedProject(std::move(loaded), displayName, chipModel);
        return true;
    }
    statusLog_ = "Failed to load MIDI: " + err;
    return false;
}

bool MIDIProjectSession::SaveToFile(const std::string& filePath) {
    std::string err;
    if (MIDIFile::SaveToFile(filePath, project_, err)) {
        project_.filePath = filePath;
        statusLog_ = "Saved MIDI to " + filePath;
        return true;
    }
    statusLog_ = "Failed to save MIDI: " + err;
    return false;
}

void MIDIProjectSession::EnsureChannelRolesCached() const {
    if (cachedChannelRoles_.revision == projectRevision_ &&
        cachedChannelRoles_.trackRoles.size() == project_.tracks.size()) {
        return;
    }
    MIDIVoiceAllocator::DetectProjectChannels(project_, cachedChannelRoles_.mainChannel,
                                              cachedChannelRoles_.bassChannel);
    cachedChannelRoles_.trackRoles.resize(project_.tracks.size());
    for (std::size_t idx = 0; idx < project_.tracks.size(); ++idx) {
        const auto& track = project_.tracks.at(idx);
        const auto roleHint = track.isMainTrack ? MIDITrackRole::Melody : track.role;
        cachedChannelRoles_.trackRoles.at(idx) = MIDIVoiceAllocator::ResolveTrackRole(
            roleHint, track.channel, cachedChannelRoles_.mainChannel, cachedChannelRoles_.bassChannel);
    }
    cachedChannelRoles_.revision = projectRevision_;
}

int MIDIProjectSession::GetMainChannel() const {
    EnsureChannelRolesCached();
    return cachedChannelRoles_.mainChannel;
}

int MIDIProjectSession::GetBassChannel() const {
    EnsureChannelRolesCached();
    return cachedChannelRoles_.bassChannel;
}

MIDITrackRole MIDIProjectSession::GetEffectiveTrackRole(std::size_t trackIdx) const {
    if (trackIdx >= project_.tracks.size()) {
        return MIDITrackRole::Harmony;
    }
    EnsureChannelRolesCached();
    return cachedChannelRoles_.trackRoles.at(trackIdx);
}

bool MIDIProjectSession::IsSortedNotesCacheValid() const noexcept {
    if (cachedSortedNotes_.revision != projectRevision_ ||
        cachedSortedNotes_.trackCount != project_.tracks.size() ||
        cachedSortedNotes_.nextNoteId != project_.nextNoteId ||
        cachedSortedNotes_.tracks.size() != project_.tracks.size()) {
        return false;
    }
    for (std::size_t idx = 0; idx < project_.tracks.size(); ++idx) {
        if (cachedSortedNotes_.tracks.at(idx).indices.size() != project_.tracks.at(idx).notes.size()) {
            return false;
        }
    }
    return true;
}

void MIDIProjectSession::EnsureSortedNotesCached() const {
    if (IsSortedNotesCacheValid()) {
        return;
    }
    cachedSortedNotes_.tracks.resize(project_.tracks.size());
    for (std::size_t tIdx = 0; tIdx < project_.tracks.size(); ++tIdx) {
        const auto& notes = project_.tracks.at(tIdx).notes;
        auto& sorted = cachedSortedNotes_.tracks.at(tIdx);
        sorted.indices.resize(notes.size());
        for (std::size_t nIdx = 0; nIdx < notes.size(); ++nIdx) {
            sorted.indices.at(nIdx) = nIdx;
        }
        std::sort(sorted.indices.begin(), sorted.indices.end(), [&notes](std::size_t a, std::size_t b) {
            return notes.at(a).startBeat < notes.at(b).startBeat;
        });
        sorted.prefixMaxEndBeat.resize(notes.size());
        double maxEnd = -1.0;
        for (std::size_t pos = 0; pos < sorted.indices.size(); ++pos) {
            const auto& note = notes.at(sorted.indices.at(pos));
            maxEnd = std::max(maxEnd, note.startBeat + note.durationBeats);
            sorted.prefixMaxEndBeat.at(pos) = maxEnd;
        }
    }
    cachedSortedNotes_.revision = projectRevision_;
    cachedSortedNotes_.trackCount = project_.tracks.size();
    cachedSortedNotes_.nextNoteId = project_.nextNoteId;
}

const SortedTrackNotes& MIDIProjectSession::GetSortedTrackNotes(std::size_t trackIdx) const {
    static const SortedTrackNotes empty{};
    if (trackIdx >= project_.tracks.size()) {
        return empty;
    }
    EnsureSortedNotesCached();
    return cachedSortedNotes_.tracks.at(trackIdx);
}

PlayheadVoiceStats MIDIProjectSession::GetPlayheadVoiceStats(double playheadBeats) const noexcept {
    PlayheadVoiceStats stats;
    const bool useCache = IsSortedNotesCacheValid();
    for (std::size_t tIdx = 0; tIdx < project_.tracks.size(); ++tIdx) {
        const auto& trk = project_.tracks.at(tIdx);
        if (trk.muted) {
            continue;
        }
        if (useCache) {
            const auto& sorted = cachedSortedNotes_.tracks.at(tIdx);
            const auto startIt =
                std::upper_bound(sorted.prefixMaxEndBeat.begin(), sorted.prefixMaxEndBeat.end(), playheadBeats);
            for (auto pos = static_cast<std::size_t>(startIt - sorted.prefixMaxEndBeat.begin());
                 pos < sorted.indices.size(); ++pos) {
                const auto& note = trk.notes.at(sorted.indices.at(pos));
                if (note.startBeat > playheadBeats) {
                    break;
                }
                if (playheadBeats < (note.startBeat + note.durationBeats)) {
                    ++stats.activeVoices;
                    if (note.assignedSidVoice < 0) {
                        ++stats.culledVoices;
                    }
                }
            }
        } else {
            for (const auto& note : trk.notes) {
                if (playheadBeats >= note.startBeat && playheadBeats < (note.startBeat + note.durationBeats)) {
                    ++stats.activeVoices;
                    if (note.assignedSidVoice < 0) {
                        ++stats.culledVoices;
                    }
                }
            }
        }
    }
    return stats;
}

} // namespace GUI::MIDI
