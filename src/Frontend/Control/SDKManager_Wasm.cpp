#include "Frontend/Control/SDKManager.h"

namespace Control {

void SDKManager::CheckSDKStatus(AppState& /*state*/) {}
void SDKManager::ExtractBundledSDK() {}
void SDKManager::DeleteSDK() {}
void SDKManager::ScanExtractedSDK(AppState& /*state*/) {}

std::string SDKManager::ResolveLibPath(const std::string& /*lib*/) {
    return {};
}

std::vector<std::string> SDKManager::GetAvailableLibraries(IDEMode /*mode*/) {
    return {};
}

}  // namespace Control
