#pragma once

#include <cstdint>
#include <expected>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace Control {

struct AppState;

class CartridgeExporter {
public:
    [[nodiscard]] static std::string Base64UrlEncode(const uint8_t* data, size_t length);
    [[nodiscard]] static nlohmann::json BuildBusJson(const AppState& state);
    [[nodiscard]] static nlohmann::json GenerateManifest(const AppState& state,
                                                         std::string_view name,
                                                         std::string_view author,
                                                         std::string_view description,
                                                         std::string_view version,
                                                         int sidModel);

    static bool ExportCartridgeToFile(const AppState& state,
                                      const std::string& manifestStr,
                                      const std::string& outPath);

    [[nodiscard]] static std::expected<std::vector<uint8_t>, std::string> BuildCartridgeZipBytes(
        const AppState& state, const std::string& manifestStr);

    [[nodiscard]] static std::expected<std::string, std::string> BuildCartridgeShareUrl(
        const AppState& state, const std::string& manifestStr);
};

}  // namespace Control
