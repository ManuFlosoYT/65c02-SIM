#include "Frontend/Platform/PlatformUtils.h"

#include <emscripten.h>
#include <filesystem>
#include <format>
#include <string>

namespace Frontend::Platform {

bool OpenURL(std::string_view url) {
    if (url.empty()) {
        return false;
    }
    std::string nullTerminatedUrl(url);
    EM_ASM({
        const u = UTF8ToString($0);
        if (u) {
            window.open(u, '_blank');
        }
    }, nullTerminatedUrl.c_str());
    return true;
}

std::filesystem::path GetExecutableDirectory() {
    return std::filesystem::current_path();
}

std::filesystem::path GetExecutablePath() {
    return {};
}

bool CanSelfUpdate() noexcept {
    return false;
}

bool ReplaceExecutableAndRestart(const std::filesystem::path& /*downloadedBinaryPath*/, std::string& outError) {
    outError = "Self-update is not supported in WebAssembly.";
    return false;
}

std::filesystem::path GetAppConfigDirectory() {
    return GetExecutableDirectory();
}

std::filesystem::path GetAppDataDirectory() {
    return GetExecutableDirectory();
}

std::filesystem::path GetTempFilePath(std::string_view filename) {
    return std::filesystem::path("/tmp") / filename;
}

char GetEnvPathDelimiter() {
    return ':';
}

std::string AppendExecutableExtension(std::string_view binaryName) {
    return std::string(binaryName);
}

std::string CaptureStackTrace() {
    return "[WASM execution stack: check browser developer console]";
}

void InstallCrashHandler() {}
void EnsurePlatformDependencies() {}
void EnsureVideoEncoderDependencies() {}

bool RunProtected(const std::function<void()>& fn, std::string& outErrorMessage) {
    try {
        fn();
        return true;
    } catch (const std::exception& e) {
        outErrorMessage = std::format("Unhandled C++ exception: {}\n\nStack trace:\n{}", e.what(), CaptureStackTrace());
        return false;
    } catch (...) {
        outErrorMessage = "Unhandled unknown C++ exception";
        return false;
    }
}

void ShowSoftKeyboard() {
    EM_ASM({ if (window.showSoftKeyboard) window.showSoftKeyboard(); });
}

void HideSoftKeyboard() {
    EM_ASM({ if (window.hideSoftKeyboard) window.hideSoftKeyboard(); });
}

bool IsTouchDevice() {
    static const bool isTouch =
        EM_ASM_INT({ return (window.matchMedia && window.matchMedia('(pointer: coarse)').matches) || ('ontouchstart' in window) || (navigator.maxTouchPoints > 0) ? 1 : 0; }) != 0;
    return isTouch;
}

}  // namespace Frontend::Platform
