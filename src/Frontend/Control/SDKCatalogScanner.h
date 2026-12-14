#pragma once

#include <filesystem>

namespace Control {

struct SDKState;

class SDKCatalogScanner {
public:
    static void ScanExtractedSDK(SDKState& sdk, const std::filesystem::path& sdkDir);
    static void ScanExtractedSDK(SDKState& sdk);
};

}  // namespace Control
