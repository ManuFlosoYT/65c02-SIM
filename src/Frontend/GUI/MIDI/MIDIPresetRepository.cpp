#include "Frontend/GUI/MIDI/MIDIPresetRepository.h"
#include "Frontend/GUI/MIDI/MIDIFile.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>

namespace GUI::MIDI {

void MIDIPresetRepository::ScanPresets(bool forceRescan) {
    if (presetsScanned_ && !forceRescan) {
        return;
    }
    presetsScanned_ = true;
    presetMidiFiles_.clear();

    std::error_code ec;
    if (!std::filesystem::exists("assets/midi", ec)) {
        return;
    }
    for (const auto& entry : std::filesystem::directory_iterator("assets/midi", ec)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const std::string ext = entry.path().extension().string();
        if (ext == ".mid" || ext == ".midi" || ext == ".MID" || ext == ".MIDI") {
            presetMidiFiles_.push_back(entry.path().string());
        }
    }
    std::ranges::sort(presetMidiFiles_);
}

void MIDIPresetRepository::RequestOpenMidi(Frontend::Platform::OpenFileCallback onPicked) const {
    const Frontend::Platform::FileDialogRequest req{
        .key = "MIDI_OpenFile",
        .title = "Open MIDI File",
        .nativeFilters = ".mid,.midi,.*",
        .webAccept = ".mid,.midi",
        .defaultPath = ".",
    };
    Frontend::Platform::OpenFile(req, std::move(onPicked));
}

void MIDIPresetRepository::RequestSaveMidiPath(std::string_view currentPath,
                                               Frontend::Platform::SavePathCallback onPathSelected) const {
    std::string defaultName = "project.mid";
    if (!currentPath.empty()) {
        defaultName = std::filesystem::path(currentPath).filename().string();
    }
    const Frontend::Platform::FileDialogRequest req{
        .key = "MIDI_SaveFile",
        .title = "Save MIDI File As",
        .nativeFilters = ".mid,.midi",
        .webAccept = ".mid,.midi",
        .defaultPath = ".",
        .defaultFileName = std::move(defaultName),
        .showOverwriteConfirmation = true,
    };
    Frontend::Platform::SaveFile(req, [cb = std::move(onPathSelected)](std::string path) {
        if (!path.ends_with(".mid") && !path.ends_with(".midi")) {
            path += ".mid";
        }
        if (cb) {
            cb(path);
        }
    });
}

std::string MIDIPresetRepository::DownloadMidi(const MIDIProject& project) const {
    std::string filename =
        project.filePath.empty() ? "project.mid" : std::filesystem::path(project.filePath).filename().string();
    if (!filename.ends_with(".mid") && !filename.ends_with(".midi")) {
        filename += ".mid";
    }
    const std::vector<std::uint8_t> bytes = MIDIFile::SerializeToBytes(project);
    Frontend::Platform::DownloadBytes(filename, bytes);
    return filename;
}

void MIDIPresetRepository::RequestExportCompiledPath(Frontend::Platform::SavePathCallback onTargetSelected) const {
    const Frontend::Platform::FileDialogRequest req{
        .key = "MIDI_ExportBinSid",
        .title = "Export Compiled .bin or .sid",
        .nativeFilters = ".bin,.sid",
        .webAccept = ".bin,.sid",
        .defaultPath = ".",
        .showOverwriteConfirmation = true,
    };
    Frontend::Platform::SaveFile(req, std::move(onTargetSelected));
}

bool MIDIPresetRepository::WriteBinaryFile(const std::string& path, std::span<const std::uint8_t> bytes,
                                           std::string& outError) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        outError = "Failed to write export file: " + path;
        return false;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) {
        outError = "Failed while writing export file: " + path;
        return false;
    }
    return true;
}

} // namespace GUI::MIDI
