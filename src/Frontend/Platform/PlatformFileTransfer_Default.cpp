#include "Frontend/Platform/PlatformFileTransfer.h"

#include <ImGuiFileDialog.h>
#include <algorithm>
#include <imgui.h>
#include <span>
#include <unordered_map>
#include <utility>

namespace Frontend::Platform {

namespace {

enum class PendingKind : std::uint8_t { OpenFile, SaveFile, OpenDirectory };

struct PendingDialog {
    PendingKind kind = PendingKind::OpenFile;
    bool centerOnViewport = false;
    OpenFileCallback onOpen;
    SavePathCallback onSave;
    DirectoryCallback onDir;
};

std::unordered_map<std::string, PendingDialog>& GetPendingDialogs() {
    static std::unordered_map<std::string, PendingDialog> dialogs;
    return dialogs;
}

}  // namespace

void OpenFile(const FileDialogRequest& req, OpenFileCallback onPicked) {
    if (ImGuiFileDialog::Instance()->IsOpened()) {
        return;
    }
    IGFD::FileDialogConfig config;
    config.path = req.defaultPath.empty() ? "." : req.defaultPath;
    config.fileName = req.defaultFileName;
    config.countSelectionMax = 1;
    config.flags = ImGuiFileDialogFlags_Modal;
    ImGuiFileDialog::Instance()->OpenDialog(
        req.key, req.title, req.nativeFilters.empty() ? nullptr : req.nativeFilters.c_str(), config);
    GetPendingDialogs()[req.key] = PendingDialog{
        .kind = PendingKind::OpenFile,
        .centerOnViewport = req.centerOnViewport,
        .onOpen = std::move(onPicked),
    };
}

void SaveFile(const FileDialogRequest& req, SavePathCallback onPathSelected) {
    if (ImGuiFileDialog::Instance()->IsOpened()) {
        return;
    }
    IGFD::FileDialogConfig config;
    config.path = req.defaultPath.empty() ? "." : req.defaultPath;
    config.fileName = req.defaultFileName;
    config.countSelectionMax = 1;
    config.flags = ImGuiFileDialogFlags_Modal;
    if (req.showOverwriteConfirmation) {
        config.flags |= ImGuiFileDialogFlags_ConfirmOverwrite;
    }
    ImGuiFileDialog::Instance()->OpenDialog(
        req.key, req.title, req.nativeFilters.empty() ? nullptr : req.nativeFilters.c_str(), config);
    GetPendingDialogs()[req.key] = PendingDialog{
        .kind = PendingKind::SaveFile,
        .centerOnViewport = req.centerOnViewport,
        .onSave = std::move(onPathSelected),
    };
}

void OpenDirectory(const FileDialogRequest& req, DirectoryCallback onDirSelected) {
    if (ImGuiFileDialog::Instance()->IsOpened()) {
        return;
    }
    IGFD::FileDialogConfig config;
    config.path = req.defaultPath.empty() ? "." : req.defaultPath;
    config.countSelectionMax = 1;
    config.flags = ImGuiFileDialogFlags_Modal;
    ImGuiFileDialog::Instance()->OpenDialog(req.key, req.title, nullptr, config);
    GetPendingDialogs()[req.key] = PendingDialog{
        .kind = PendingKind::OpenDirectory,
        .centerOnViewport = req.centerOnViewport,
        .onDir = std::move(onDirSelected),
    };
}

void DownloadBytes(std::string_view /*filename*/, std::span<const uint8_t> /*data*/) {}

void FetchUrlFile(std::string_view /*url*/, std::string_view /*filename*/, OpenFileCallback /*onFetched*/) {}

void ShowNotification(std::string_view /*message*/) {}

void PollPendingDialogs() {
    auto& pending = GetPendingDialogs();
    if (pending.empty()) {
        return;
    }

    std::vector<std::string> keys;
    keys.reserve(pending.size());
    for (const auto& [key, _] : pending) {
        keys.push_back(key);
    }

    for (const auto& key : keys) {
        auto it = pending.find(key);
        if (it == pending.end()) {
            continue;
        }
        if (ImGuiFileDialog::Instance()->IsOpened(key)) {
            const ImGuiViewport* viewport = ImGui::GetMainViewport();
            const ImVec2 targetSize = it->second.centerOnViewport
                ? ImVec2(viewport->WorkSize.x * 0.75F, viewport->WorkSize.y * 0.75F)
                : ImVec2(std::min(viewport->WorkSize.x * 0.9F, std::max(600.0F, viewport->WorkSize.x * 0.55F)),
                         std::min(viewport->WorkSize.y * 0.9F, std::max(400.0F, viewport->WorkSize.y * 0.55F)));
            ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5F, 0.5F));
            ImGui::SetNextWindowSize(targetSize, ImGuiCond_Appearing);
        }

        if (ImGuiFileDialog::Instance()->Display(
                key, ImGuiWindowFlags_NoCollapse, ImVec2(400.0F, 300.0F), ImVec2(32767.0F, 32767.0F))) {
            PendingDialog entry = std::move(it->second);
            pending.erase(it);
            const bool isOk = ImGuiFileDialog::Instance()->IsOk();
            std::string filePath = isOk ? ImGuiFileDialog::Instance()->GetFilePathName() : std::string{};
            std::string dirPath = isOk ? ImGuiFileDialog::Instance()->GetCurrentPath() : std::string{};
            ImGuiFileDialog::Instance()->Close();

            if (isOk) {
                switch (entry.kind) {
                    case PendingKind::OpenFile:
                        if (entry.onOpen) {
                            entry.onOpen(PickedFile{.pathOrName = std::move(filePath), .bytes = {}, .isInMemory = false});
                        }
                        break;
                    case PendingKind::SaveFile:
                        if (entry.onSave) {
                            entry.onSave(filePath);
                        }
                        break;
                    case PendingKind::OpenDirectory:
                        if (entry.onDir) {
                            entry.onDir(dirPath);
                        }
                        break;
                }
            }
        }
    }
}

void ClearPendingCallbacks() {
    GetPendingDialogs().clear();
}

bool IsAnyDialogOpen() noexcept {
    return ImGuiFileDialog::Instance()->IsOpened();
}

}  // namespace Frontend::Platform
