#pragma once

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

}  // namespace Frontend::Platform
