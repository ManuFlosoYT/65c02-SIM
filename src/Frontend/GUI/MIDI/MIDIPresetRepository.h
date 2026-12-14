#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "Frontend/Platform/PlatformFileTransfer.h"

namespace GUI::MIDI {

struct MIDIProject;

class MIDIPresetRepository {
public:
    MIDIPresetRepository() = default;

    void ScanPresets(bool forceRescan = false);
    [[nodiscard]] const std::vector<std::string>& GetPresetFiles() const noexcept { return presetMidiFiles_; }

    void RequestOpenMidi(Frontend::Platform::OpenFileCallback onPicked) const;
    void RequestSaveMidiPath(std::string_view currentPath, Frontend::Platform::SavePathCallback onPathSelected) const;
    std::string DownloadMidi(const MIDIProject& project) const;

    void RequestExportCompiledPath(Frontend::Platform::SavePathCallback onTargetSelected) const;
    [[nodiscard]] bool WriteBinaryFile(const std::string& path, std::span<const std::uint8_t> bytes,
                                       std::string& outError) const;

private:
    std::vector<std::string> presetMidiFiles_;
    bool presetsScanned_ = false;
};

} // namespace GUI::MIDI
