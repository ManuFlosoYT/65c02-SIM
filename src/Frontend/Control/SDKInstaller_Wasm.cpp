#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Platform/PlatformUtils.h"

#include <filesystem>

namespace Control {

std::filesystem::path SDKInstaller::GetSDKDir() {
    return Frontend::Platform::GetAppDataDirectory() / "SDK";
}

bool SDKInstaller::IsInstalled() {
    return false;
}

void SDKInstaller::ExtractBundledSDK() {}
void SDKInstaller::DeleteSDK() {}
void SDKInstaller::WriteManifest() {}

std::string SDKInstaller::GetExtractedVersion() {
    return {};
}

}  // namespace Control
