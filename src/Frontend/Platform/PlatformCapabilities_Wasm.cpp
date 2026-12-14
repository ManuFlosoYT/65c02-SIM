#include "Frontend/Platform/PlatformCapabilities.h"

namespace Frontend::Platform {

bool SupportsLocalRecording() noexcept { return false; }
bool SupportsIDE() noexcept { return false; }
bool SupportsAutoReload() noexcept { return false; }
bool SupportsESP8266() noexcept { return false; }
bool SupportsCartridgeExport() noexcept { return false; }
bool SupportsScripts() noexcept { return false; }
bool SupportsDebugSymbols() noexcept { return false; }
bool SupportsSDKUpdates() noexcept { return false; }
bool SupportsLocalFilesystem() noexcept { return false; }
const char* DefaultGLSLVersion() noexcept { return "#version 100"; }

}  // namespace Frontend::Platform
