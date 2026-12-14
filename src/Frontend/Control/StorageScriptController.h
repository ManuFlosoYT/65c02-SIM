#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Hardware {
class SDCard;
}

namespace Control {

struct AppState;
class BackendLifecycleController;

class StorageScriptController {
public:
    StorageScriptController(AppState& state, BackendLifecycleController& lifecycle) noexcept;

    void SyncUIStateFromEmulator();

    bool SaveState(const std::string& path);
    bool LoadState(const std::string& path);
    bool LoadSavestateFromMemory(std::span<const uint8_t> bytes, std::string_view tempName = "shared_demo.savestate");
    [[nodiscard]] std::expected<std::vector<uint8_t>, std::string> ExportSavestateBytes(std::string& outDefaultFilename);

    void LoadScript(const std::string& path);
    void LoadScriptFromMemory(std::string_view filename, std::span<const uint8_t> bytes);
    void StopScript();

    void CreateAndMountSDImage(const std::string& path, bool downloadInBrowser = false);
    void MountSDImage(const std::string& path);
    void MountSDImageFromMemory(std::string_view filename, std::span<const uint8_t> bytes);
    [[nodiscard]] std::expected<std::vector<uint8_t>, std::string> ReadMountedSDImageBytes(std::string& outFilename);
    void RequestMountFolder(const std::string& folderPath);
    void ConfirmMountFolder(bool createSentinelAndAllowDeletion);
    void MutateSDCardSafely(const std::function<void(Hardware::SDCard&)>& fn);

private:
    AppState& state_;
    BackendLifecycleController& lifecycle_;
};

}  // namespace Control
