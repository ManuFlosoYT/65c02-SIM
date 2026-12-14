#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/Control/UIModalState.h"

namespace Control {

struct AppState;
class RecordingController;

class SessionController {
public:
    explicit SessionController(AppState& state, RecordingController* recording = nullptr) noexcept;

    void SetRecordingController(RecordingController* recording) noexcept { recording_ = recording; }

    bool CreateBackend(int sidSampleRate = 48000);
    void DestroyBackend();
    bool RecreateBackend(int sidSampleRate = 48000, bool reloadRom = true);
    void TriggerBackendError(std::string_view summary, bool fatal = true);
    void ConnectBackendCallbacksAndConfig();
    void EnsureBackendStartedWithInitialRom();

    bool LoadRomOrCartridge(const std::string& path,
                            const std::vector<uint8_t>& data = {},
                            bool showLoadedPopup = false,
                            bool showErrorPopup = false);

    bool LoadSavestateFromMemory(std::span<const uint8_t> bytes, std::string_view virtualPath = "/tmp/shared_demo.savestate");

    void ExecuteReset();
    void ExecuteEjectCartridge();
    void EjectCurrentRom();
    [[nodiscard]] bool ShouldPromptCartridgeSDSave() const;
    void PromptOrExecuteCartridgeAction(PendingCartridgeAction action);
    void ConfirmCartridgeAction(bool saveChanges);

    bool SaveState(const std::string& path);
    bool LoadState(const std::string& path);
    void LoadScript(const std::string& path);
    void LoadScriptFromMemory(std::string_view filename, std::span<const uint8_t> bytes);

    void CreateAndMountSDImage(const std::string& path, bool downloadInBrowser = false);
    void MountSDImage(const std::string& path);
    void MountSDImageFromMemory(std::string_view filename, std::span<const uint8_t> bytes);
    void RequestMountFolder(const std::string& folderPath);
    void ConfirmMountFolder(bool createSentinelAndAllowDeletion);

    [[nodiscard]] AppState& State() noexcept { return state_; }
    [[nodiscard]] const AppState& State() const noexcept { return state_; }

private:
    AppState& state_;
    RecordingController* recording_ = nullptr;
};

}  // namespace Control
