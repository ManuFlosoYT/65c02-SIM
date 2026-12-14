#pragma once

#include <string_view>

namespace Frontend::Platform {

[[nodiscard]] bool SupportsLocalRecording() noexcept;
[[nodiscard]] bool SupportsIDE() noexcept;
[[nodiscard]] bool SupportsAutoReload() noexcept;
[[nodiscard]] bool SupportsESP8266() noexcept;
[[nodiscard]] bool SupportsCartridgeExport() noexcept;
[[nodiscard]] bool SupportsScripts() noexcept;
[[nodiscard]] bool SupportsDebugSymbols() noexcept;
[[nodiscard]] bool SupportsSDKUpdates() noexcept;
[[nodiscard]] bool SupportsLocalFilesystem() noexcept;
[[nodiscard]] const char* DefaultGLSLVersion() noexcept;

void StartTextInput() noexcept;
void SetClipboardText(std::string_view text) noexcept;

}  // namespace Frontend::Platform
