#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace Control {

enum class DebuggerMode : std::uint8_t {
    Settings = 0,
    Disassembly = 1,
    Profiler = 2,
    Debugger = 3,
    Breakpoints = 4,
    MemoryLayout = 5,
    DataInspector = 6,
    LogicAnalyzer = 7,
    NetworkSniffer = 8,
    MemoryScanner = 9
};

struct DebuggerState {
    bool open = false;
    DebuggerMode mode = DebuggerMode::Settings;
};

struct UpdateState {
    std::atomic<bool> available{false};
    std::string latestVersionTag;
    std::string expectedFilename;
    std::string releasePageUrl;
    std::string downloadUrl;
    std::string sha256Url;
    std::string expectedSha256;
    std::string replaceError;

    UpdateState() = default;
    UpdateState(const UpdateState& other)
        : available(other.available.load()),
          latestVersionTag(other.latestVersionTag),
          expectedFilename(other.expectedFilename),
          releasePageUrl(other.releasePageUrl),
          downloadUrl(other.downloadUrl),
          sha256Url(other.sha256Url),
          expectedSha256(other.expectedSha256),
          replaceError(other.replaceError) {}
    UpdateState& operator=(const UpdateState& other) {
        if (this != &other) {
            available.store(other.available.load());
            latestVersionTag = other.latestVersionTag;
            expectedFilename = other.expectedFilename;
            releasePageUrl = other.releasePageUrl;
            downloadUrl = other.downloadUrl;
            sha256Url = other.sha256Url;
            expectedSha256 = other.expectedSha256;
            replaceError = other.replaceError;
        }
        return *this;
    }
};

enum class PendingCartridgeAction : std::uint8_t {
    None,
    Reset,
    Eject,
    Exit
};

struct PopupState {
    std::string sdCardPendingMountFolder;
    uint64_t watchdogLastCycles = 0;
    uint64_t watchdogLastProgressMs = 0;
    bool sdCardDisabled = false;
    bool sdCardWebWarning = false;
    bool sdCardMountSentinelWarning = false;
    bool showCartridgeSavePrompt = false;
    bool showCartridgeLoaded = false;
    bool showErrorLoadingRom = false;
    bool showErrorSavingState = false;
    bool showSavestateFeedback = false;
    PendingCartridgeAction pendingCartridgeAction = PendingCartridgeAction::None;
    bool backendFrozen = false;
    bool watchdogTracking = false;

    static constexpr uint64_t kFreezeTimeoutMs = 5000;

    void ResetWatchdog() noexcept {
        backendFrozen = false;
        watchdogTracking = false;
    }

    void UpdateWatchdog(bool shouldBeEmitting, uint64_t currentCycles, uint64_t nowMs) noexcept {
        if (!shouldBeEmitting || backendFrozen) {
            watchdogTracking = false;
            return;
        }
        if (!watchdogTracking || currentCycles != watchdogLastCycles) {
            watchdogTracking = true;
            watchdogLastCycles = currentCycles;
            watchdogLastProgressMs = nowMs;
            return;
        }
        if (nowMs >= watchdogLastProgressMs && (nowMs - watchdogLastProgressMs) >= kFreezeTimeoutMs) {
            backendFrozen = true;
            watchdogTracking = false;
        }
    }
};

enum class SDKPromptMode : std::uint8_t {
    None = 0,
    Missing = 1,
    Outdated = 2
};

struct SDKState {
    std::vector<std::string> roms;
    std::vector<std::string> midis;
    std::vector<std::string> vrams;
    bool loaded = false;
    bool showPopup = false;
    bool showUpdatePopup = false;
    bool showIgnoreConfirmPopup = false;
    bool ignoreMissingPermanently = false;
    bool ignoreOutdatedPermanently = false;
    SDKPromptMode promptMode = SDKPromptMode::None;
    std::string extractedVersion;
    std::string expectedFilename = "SDK.zip";
    std::string releaseTag;
    std::string releasePageUrl;
    std::string downloadUrl;
    std::string expectedSha256;
    bool sha256FetchStarted = false;
};

}  // namespace Control
