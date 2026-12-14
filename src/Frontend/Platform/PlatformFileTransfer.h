#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Frontend::Platform {

struct FileDialogRequest {
    std::string key;
    std::string title;
    std::string nativeFilters;
    std::string webAccept;
    std::string defaultPath = ".";
    std::string defaultFileName;
    bool centerOnViewport = false;
    bool showOverwriteConfirmation = false;
};

struct PickedFile {
    std::string pathOrName;
    std::vector<uint8_t> bytes;
    bool isInMemory = false;
};

using OpenFileCallback = std::function<void(const PickedFile&)>;
using SavePathCallback = std::function<void(const std::string& path)>;
using DirectoryCallback = std::function<void(const std::string& folderPath)>;

void OpenFile(const FileDialogRequest& req, OpenFileCallback onPicked);
void SaveFile(const FileDialogRequest& req, SavePathCallback onPathSelected);
void OpenDirectory(const FileDialogRequest& req, DirectoryCallback onDirSelected);
void DownloadBytes(std::string_view filename, std::span<const uint8_t> data);
void FetchUrlFile(std::string_view url, std::string_view filename, OpenFileCallback onFetched);
void ShowNotification(std::string_view message);
void PollPendingDialogs();
void ClearPendingCallbacks();

[[nodiscard]] bool IsAnyDialogOpen() noexcept;

}  // namespace Frontend::Platform
