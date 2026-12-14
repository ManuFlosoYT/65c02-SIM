#include "Frontend/Control/StorageScriptController.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/BackendLifecycleController.h"
#include "Frontend/Control/SDUtils.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace Control {

namespace {

std::vector<uint8_t> ReadFileBytes(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        return {};
    }
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

bool WriteTempBytes(const std::filesystem::path& path, std::span<const uint8_t> bytes) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    ofs.close();
    return static_cast<bool>(ofs);
}

}  // namespace

StorageScriptController::StorageScriptController(AppState& state, BackendLifecycleController& lifecycle) noexcept
    : state_(state), lifecycle_(lifecycle) {}

void StorageScriptController::SyncUIStateFromEmulator() {
    if (!state_.backend) {
        return;
    }
    state_.rom.loaded = true;
    state_.emulation.gpuEnabled = state_.backend->IsGPUEnabled();
    state_.emulation.instructionsPerFrame = state_.backend->GetTargetIPS();
    state_.emulation.cycleAccurate = state_.backend->IsCycleAccurate();
    state_.emulation.autoReload = state_.backend->IsAutoReloadEnabled();
    state_.emulation.sdLatencyEnabled = state_.backend->GetSDCard().IsReadLatencyEnabled();
    state_.rom.bin = state_.backend->GetCurrentBinPath();
}

bool StorageScriptController::SaveState(const std::string& path) {
    if (!state_.backend) {
        return false;
    }
    state_.backend->Pause();
    if (!state_.backend->SaveState(path)) {
        state_.popups.showErrorSavingState = true;
        return false;
    }
    return true;
}

bool StorageScriptController::LoadState(const std::string& path) {
    if (!state_.backend) {
        return false;
    }
    state_.backend->Pause();
    state_.backend->LoadState(path, state_.emulation.forceLoadSaveState);
    const auto loadResult = state_.backend->GetLastLoadResult();
    const bool loadedOk = loadResult == Core::SavestateLoadResult::Success ||
                          loadResult == Core::SavestateLoadResult::VersionMismatch ||
                          loadResult == Core::SavestateLoadResult::HashMismatch;
    if (loadedOk) {
        SyncUIStateFromEmulator();
    }
    if (loadResult != Core::SavestateLoadResult::Success) {
        state_.popups.showSavestateFeedback = true;
    }
    return loadedOk;
}

bool StorageScriptController::LoadSavestateFromMemory(std::span<const uint8_t> bytes, std::string_view tempName) {
    if (bytes.empty()) {
        return false;
    }
    if (!state_.backend && !lifecycle_.CreateBackend(state_.cachedSidSampleRate)) {
        return false;
    }
    const auto tempPath = Frontend::Platform::GetTempFilePath(tempName.empty() ? "shared_demo.savestate" : tempName);
    if (!WriteTempBytes(tempPath, bytes)) {
        return false;
    }
    state_.backend->Pause();
    if (state_.backend->LoadState(tempPath.string(), true)) {
        SyncUIStateFromEmulator();
        state_.backend->Resume();
        return true;
    }
    return false;
}

std::expected<std::vector<uint8_t>, std::string> StorageScriptController::ExportSavestateBytes(
    std::string& outDefaultFilename) {
    if (!state_.backend) {
        return std::unexpected("Backend is not initialized.");
    }
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    outDefaultFilename = std::format("savestate_{:%Y-%m-%d_%H-%M-%S}.savestate", now);

    const auto tempPath = Frontend::Platform::GetTempFilePath("export_save.savestate");
    if (!SaveState(tempPath.string())) {
        return std::unexpected("Failed to save emulator state.");
    }
    std::vector<uint8_t> bytes = ReadFileBytes(tempPath);
    if (bytes.empty()) {
        return std::unexpected("Failed to read exported savestate bytes.");
    }
    return bytes;
}

void StorageScriptController::LoadScript(const std::string& path) {
    state_.script.path = path;
    state_.script.loaded = true;
    state_.script.showConsole = true;
    if (state_.backend) {
        state_.backend->Pause();
        state_.backend->GetScriptEngine().LoadAndRun(path);
    }
}

void StorageScriptController::LoadScriptFromMemory(std::string_view filename, std::span<const uint8_t> bytes) {
    if (bytes.empty()) {
        return;
    }
    const auto tempPath = Frontend::Platform::GetTempFilePath(filename);
    if (WriteTempBytes(tempPath, bytes)) {
        LoadScript(tempPath.string());
    }
}

void StorageScriptController::StopScript() {
    if (state_.backend) {
        state_.backend->GetScriptEngine().Stop();
    }
    state_.script.loaded = false;
}

void StorageScriptController::CreateAndMountSDImage(const std::string& path, bool downloadInBrowser) {
    std::string finalPath = path;
    if (finalPath.size() < 4 || finalPath.substr(finalPath.size() - 4) != ".img") {
        finalPath += ".img";
    }
    const std::string createPath = downloadInBrowser
        ? Frontend::Platform::GetTempFilePath("new_sd.img").string()
        : finalPath;
    if (!Control::CreateFAT16Image(createPath)) {
        return;
    }
    if (downloadInBrowser) {
        const std::vector<uint8_t> buffer = ReadFileBytes(createPath);
        if (!buffer.empty()) {
            Frontend::Platform::DownloadBytes("new_sd.img", buffer);
        }
    }
    MountSDImage(createPath);
}

void StorageScriptController::MountSDImage(const std::string& path) {
    if (Control::IsSDCardEnabled(state_.backend.get()) && state_.backend) {
        state_.backend->GetSDCard().Mount(path);
    } else {
        state_.popups.sdCardDisabled = true;
    }
}

void StorageScriptController::MountSDImageFromMemory(std::string_view filename, std::span<const uint8_t> bytes) {
    if (!Control::IsSDCardEnabled(state_.backend.get()) || !state_.backend) {
        state_.popups.sdCardDisabled = true;
        return;
    }
    const auto tempPath = Frontend::Platform::GetTempFilePath(filename);
    if (!WriteTempBytes(tempPath, bytes)) {
        return;
    }
    state_.backend->GetSDCard().Mount(tempPath.string());
    state_.popups.sdCardWebWarning = true;
}

std::expected<std::vector<uint8_t>, std::string> StorageScriptController::ReadMountedSDImageBytes(
    std::string& outFilename) {
    if (!state_.backend || !state_.backend->GetSDCard().IsMounted()) {
        return std::unexpected("No SD card image is mounted.");
    }
    const std::filesystem::path sdPath = state_.backend->GetSDCard().GetMountedPath();
    outFilename = sdPath.filename().string();
    if (outFilename.empty()) {
        outFilename = "sdcard.img";
    }
    std::vector<uint8_t> bytes = ReadFileBytes(sdPath);
    if (bytes.empty()) {
        return std::unexpected("Failed to read mounted SD card image.");
    }
    return bytes;
}

void StorageScriptController::RequestMountFolder(const std::string& folderPath) {
    const std::filesystem::path hostFolder(std::u8string(folderPath.begin(), folderPath.end()));
    if (folderPath.empty() || !std::filesystem::is_directory(hostFolder)) {
        return;
    }
    if (!Control::IsSDCardEnabled(state_.backend.get())) {
        state_.popups.sdCardDisabled = true;
        return;
    }
    if (std::filesystem::exists(hostFolder / ".65C02_SIM_mount")) {
        Control::MountFolder(state_.backend.get(), folderPath, true);
    } else {
        state_.popups.sdCardMountSentinelWarning = true;
        state_.popups.sdCardPendingMountFolder = folderPath;
    }
}

void StorageScriptController::ConfirmMountFolder(bool createSentinelAndAllowDeletion) {
    const std::string pending = state_.popups.sdCardPendingMountFolder;
    state_.popups.sdCardPendingMountFolder.clear();
    if (pending.empty()) {
        return;
    }
    if (createSentinelAndAllowDeletion) {
        Control::CreateMountSentinel(pending);
        Control::MountFolder(state_.backend.get(), pending, true);
    } else {
        Control::MountFolder(state_.backend.get(), pending, false);
    }
}

void StorageScriptController::MutateSDCardSafely(const std::function<void(Hardware::SDCard&)>& fn) {
    if (!state_.backend) {
        return;
    }
    const bool wasRunning = !state_.backend->IsPaused();
    state_.backend->Pause();
    state_.backend->WaitUntilSafeToMutate();
    fn(state_.backend->GetSDCard());
    if (wasRunning) {
        state_.backend->Resume();
    }
}

}  // namespace Control
