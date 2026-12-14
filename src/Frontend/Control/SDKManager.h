#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Control {

struct SDKState;
enum class IDEMode : std::uint8_t;

class SDKManager {
public:
    static void CheckSDKStatus(SDKState& sdk);
    static void ReinstallSDK(SDKState& sdk);

    static void ExtractBundledSDK();
    static void DeleteSDK();
    static void ScanExtractedSDK(SDKState& sdk);

    static bool LoadWebCatalogJson(SDKState& sdk, std::span<const uint8_t> jsonBytes);

    static std::string ResolveLibPath(const std::string& lib);
    static std::vector<std::string> GetAvailableLibraries(IDEMode mode);
};

}  // namespace Control
