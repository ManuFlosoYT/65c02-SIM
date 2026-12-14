#include "Frontend/Control/SDKManager.h"

#include <nlohmann/json.hpp>

#include "Frontend/Control/UIModalState.h"
#include "Hardware/Core/Logger.h"

namespace Control {

void SDKManager::CheckSDKStatus(SDKState& /*sdk*/) {}
void SDKManager::ReinstallSDK(SDKState& /*sdk*/) {}
void SDKManager::ExtractBundledSDK() {}
void SDKManager::DeleteSDK() {}
void SDKManager::ScanExtractedSDK(SDKState& /*sdk*/) {}

bool SDKManager::LoadWebCatalogJson(SDKState& sdk, std::span<const uint8_t> jsonBytes) {
    try {
        const std::string jsonStr(reinterpret_cast<const char*>(jsonBytes.data()), jsonBytes.size());
        const auto j = nlohmann::json::parse(jsonStr);
        sdk.roms.clear();
        sdk.midis.clear();
        sdk.vrams.clear();
        if (j.contains("roms") && j["roms"].is_array()) {
            for (const auto& r : j["roms"]) {
                sdk.roms.push_back(r.get<std::string>());
            }
        }
        if (j.contains("midis") && j["midis"].is_array()) {
            for (const auto& m : j["midis"]) {
                sdk.midis.push_back(m.get<std::string>());
            }
        }
        if (j.contains("vrams") && j["vrams"].is_array()) {
            for (const auto& v : j["vrams"]) {
                sdk.vrams.push_back(v.get<std::string>());
            }
        }
        sdk.loaded = true;
        return true;
    } catch (...) {
        Core::Logger::Error("Failed to parse roms.json");
        return false;
    }
}

std::string SDKManager::ResolveLibPath(const std::string& /*lib*/) {
    return {};
}

std::vector<std::string> SDKManager::GetAvailableLibraries(IDEMode /*mode*/) {
    return {};
}

}  // namespace Control
