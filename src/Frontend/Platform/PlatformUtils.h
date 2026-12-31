#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace Frontend::Platform {

bool OpenURL(std::string_view url);
std::filesystem::path GetExecutableDirectory();
[[nodiscard]] std::filesystem::path GetExecutablePath();
[[nodiscard]] std::filesystem::path FindExecutableInPath(std::string_view name);
[[nodiscard]] bool CanSelfUpdate() noexcept;
[[nodiscard]] bool ReplaceExecutableAndRestart(const std::filesystem::path& downloadedBinaryPath,
                                               std::string& outError);
std::filesystem::path GetAppConfigDirectory();
std::filesystem::path GetAppDataDirectory();
std::filesystem::path GetTempFilePath(std::string_view filename);
char GetEnvPathDelimiter();
std::string AppendExecutableExtension(std::string_view binaryName);
std::string CaptureStackTrace();

void InstallCrashHandler();
void EnsurePlatformDependencies();
void EnsureVideoEncoderDependencies();
bool RunProtected(const std::function<void()>& fn, std::string& outErrorMessage);
void ShowSoftKeyboard();
[[nodiscard]] bool IsTouchDevice();

}  // namespace Frontend::Platform
