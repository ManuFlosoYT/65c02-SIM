#include "Frontend/Platform/PlatformCapabilities.h"

namespace Frontend::Platform {

bool SupportsLocalRecording() noexcept { return true; }
bool SupportsIDE() noexcept { return true; }
bool SupportsAutoReload() noexcept { return true; }
bool SupportsESP8266() noexcept { return true; }
bool SupportsCartridgeExport() noexcept { return true; }
bool SupportsScripts() noexcept { return true; }
bool SupportsDebugSymbols() noexcept { return true; }
bool SupportsSDKUpdates() noexcept { return true; }
bool SupportsLocalFilesystem() noexcept { return true; }
const char* DefaultGLSLVersion() noexcept { return "#version 130"; }

}  // namespace Frontend::Platform
