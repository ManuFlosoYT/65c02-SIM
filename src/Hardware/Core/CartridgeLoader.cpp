#include "Hardware/Core/CartridgeLoader.h"
#include "Hardware/Core/CartridgeManifestParser.h"
#include "Hardware/Core/CartridgeZipIO.h"

namespace Core {

bool CartridgeLoader::Load(const std::string& path, Cartridge& outCartridge, std::string& errorMsg) {
    return CartridgeZipIO::Load(path, outCartridge, errorMsg);
}

bool CartridgeLoader::LoadFromMemory(std::span<const uint8_t> data, Cartridge& outCartridge, std::string& errorMsg) {
    return CartridgeZipIO::LoadFromMemory(data, outCartridge, errorMsg);
}

bool CartridgeLoader::LoadFromMemory(const uint8_t* data, size_t size, Cartridge& outCartridge, std::string& errorMsg) {
    return LoadFromMemory(std::span<const uint8_t>(data, size), outCartridge, errorMsg);
}

bool CartridgeLoader::SaveSDToZip(const Cartridge& cart) {
    return CartridgeZipIO::SaveSDToZip(cart);
}

void CartridgeLoader::ParseConfig(const nlohmann::json& manifestJson, Cartridge& outCartridge) {
    CartridgeManifestParser::ParseConfig(manifestJson, outCartridge);
}

void CartridgeLoader::ParseBus(const nlohmann::json& manifestJson, Cartridge& outCartridge) {
    CartridgeManifestParser::ParseBus(manifestJson, outCartridge);
}

}  // namespace Core
