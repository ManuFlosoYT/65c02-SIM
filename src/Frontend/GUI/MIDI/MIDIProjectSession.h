#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>
#include "Frontend/GUI/MIDI/MIDIFile.h"
#include "Hardware/Audio/SID.h"

namespace GUI::MIDI {

struct PlayheadVoiceStats {
    int activeVoices = 0;
    int culledVoices = 0;
};

struct SortedTrackNotes {
    std::vector<std::size_t> indices;
    std::vector<double> prefixMaxEndBeat;
};

class MIDIProjectSession {
public:
    static constexpr std::size_t MAX_UNDO_STATES = 32;
    using LoopRegionCallback = std::function<void(double startBeats, double endBeats)>;

    MIDIProjectSession() = default;

    void SetLoopRegionCallback(LoopRegionCallback callback) { onLoopRegionChanged_ = std::move(callback); }

    void PushUndoState();
    void PerformUndo(Hardware::SIDModel chipModel);
    void PerformRedo(Hardware::SIDModel chipModel);

    void CopySelectedNotes();
    void PasteNotes(double playheadBeats, Hardware::SIDModel chipModel);
    void DeleteSelectedNotes(Hardware::SIDModel chipModel);

    void AddTrack(Hardware::SIDModel chipModel);
    void RemoveTrack(Hardware::SIDModel chipModel);
    void ClearTrackNotes(std::size_t trackIdx, Hardware::SIDModel chipModel);
    void SetMainTrack(std::size_t trackIdx, Hardware::SIDModel chipModel);

    double RecomputeAllocation(Hardware::SIDModel chipModel);

    void InitDefaultProject(Hardware::SIDModel chipModel);
    bool LoadFromFile(const std::string& filePath, Hardware::SIDModel chipModel);
    bool LoadFromBytes(const std::vector<std::uint8_t>& data, const std::string& displayName,
                       Hardware::SIDModel chipModel);
    bool SaveToFile(const std::string& filePath);

    [[nodiscard]] MIDIProject& GetProject() noexcept { return project_; }
    [[nodiscard]] const MIDIProject& GetProject() const noexcept { return project_; }

    [[nodiscard]] std::size_t GetSelectedTrackIndex() const noexcept { return selectedTrackIndex_; }
    void SetSelectedTrackIndex(std::size_t idx) noexcept { selectedTrackIndex_ = idx; }

    [[nodiscard]] const std::vector<MIDINote>& GetCopiedNotes() const noexcept { return copiedNotes_; }
    [[nodiscard]] bool CanUndo() const noexcept { return !undoStack_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !redoStack_.empty(); }

    [[nodiscard]] const std::string& GetStatusLog() const noexcept { return statusLog_; }
    void SetStatusLog(std::string log) { statusLog_ = std::move(log); }

    [[nodiscard]] std::uint64_t GetProjectRevision() const noexcept { return projectRevision_; }

    [[nodiscard]] int GetMainChannel() const;
    [[nodiscard]] int GetBassChannel() const;
    [[nodiscard]] MIDITrackRole GetEffectiveTrackRole(std::size_t trackIdx) const;
    [[nodiscard]] const SortedTrackNotes& GetSortedTrackNotes(std::size_t trackIdx) const;
    [[nodiscard]] PlayheadVoiceStats GetPlayheadVoiceStats(double playheadBeats) const noexcept;

private:
    void ApplyLoadedProject(MIDIProject loaded, const std::string& displayName, Hardware::SIDModel chipModel);
    void EnsureChannelRolesCached() const;
    [[nodiscard]] bool IsSortedNotesCacheValid() const noexcept;
    void EnsureSortedNotesCached() const;

    struct CachedChannelRoles {
        std::uint64_t revision = std::numeric_limits<std::uint64_t>::max();
        int mainChannel = -1;
        int bassChannel = -1;
        std::vector<MIDITrackRole> trackRoles;
    };

    struct CachedSortedNotes {
        std::uint64_t revision = std::numeric_limits<std::uint64_t>::max();
        std::size_t trackCount = 0;
        std::uint32_t nextNoteId = 0;
        std::vector<SortedTrackNotes> tracks;
    };

    MIDIProject project_;
    std::size_t selectedTrackIndex_ = 0;

    std::vector<MIDIProject> undoStack_;
    std::vector<MIDIProject> redoStack_;
    std::vector<MIDINote> copiedNotes_;

    LoopRegionCallback onLoopRegionChanged_;
    std::uint64_t projectRevision_ = 0;
    mutable CachedChannelRoles cachedChannelRoles_;
    mutable CachedSortedNotes cachedSortedNotes_;

    std::string statusLog_ = "Ready — Click Piano Roll to place & audition SID notes.";
};

} // namespace GUI::MIDI
