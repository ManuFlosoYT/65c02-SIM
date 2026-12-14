#include "Frontend/Control/CartridgeExporter.h"

#include <miniz.h>
#include <cstring>
#include <filesystem>
#include <format>

#include "Frontend/Control/AppState.h"
#include "Hardware/Core/Logger.h"

namespace Control {

namespace {
const Core::Cartridge emptyCart;

void PopulateZipArchive(mz_zip_archive& zip, const AppState& state, const std::string& manifestStr) {
    mz_zip_writer_add_mem(&zip, "manifest.json", manifestStr.data(), manifestStr.size(), MZ_BEST_COMPRESSION);

    const auto& cart = state.backend ? state.backend->GetCartridge() : emptyCart;
    if (cart.loaded && !cart.romData.empty()) {
        mz_zip_writer_add_mem(&zip, "rom.bin", cart.romData.data(), cart.romData.size(), MZ_BEST_COMPRESSION);
    } else if (!state.rom.data.empty()) {
        mz_zip_writer_add_mem(&zip, "rom.bin", state.rom.data.data(), state.rom.data.size(), MZ_BEST_COMPRESSION);
    } else if (!state.rom.bin.empty() && std::filesystem::exists(state.rom.bin)) {
        mz_zip_writer_add_file(&zip, "rom.bin", state.rom.bin.c_str(), nullptr, 0, MZ_BEST_COMPRESSION);
    }

    if (cart.loaded && !cart.vramData.empty()) {
        mz_zip_writer_add_mem(&zip, "vram.bin", cart.vramData.data(), cart.vramData.size(), MZ_BEST_COMPRESSION);
    }

    if (state.backend && state.backend->GetSDCard().IsMounted()) {
        const std::string sdPath = state.backend->GetSDCard().GetMountedPath();
        if (!mz_zip_writer_add_file(&zip, "sdcard.img", sdPath.c_str(), nullptr, 0, MZ_BEST_COMPRESSION)) {
            Core::Logger::Warn("Warning: Could not read mounted SD Card file for export: {}", sdPath);
        }
    }
}

}  // namespace

std::string CartridgeExporter::Base64UrlEncode(const uint8_t* data, size_t length) {
    static constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string encoded;
    encoded.reserve(((length + 2) / 3) * 4);
    for (size_t i = 0; i < length; i += 3) {
        uint32_t val = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < length) {
            val |= static_cast<uint32_t>(data[i + 1]) << 8;
        }
        if (i + 2 < length) {
            val |= static_cast<uint32_t>(data[i + 2]);
        }
        encoded.push_back(table[(val >> 18) & 0x3F]);
        encoded.push_back(table[(val >> 12) & 0x3F]);
        if (i + 1 < length) {
            encoded.push_back(table[(val >> 6) & 0x3F]);
        }
        if (i + 2 < length) {
            encoded.push_back(table[val & 0x3F]);
        }
    }
    return encoded;
}

nlohmann::json CartridgeExporter::BuildBusJson(const AppState& state) {
    auto busArray = nlohmann::json::array();
    if (!state.backend) {
        return busArray;
    }
    for (const auto& reg : state.backend->GetMem().GetRegisteredDevices()) {
        if (reg.isVirtual || !reg.device) {
            continue;
        }
        busArray.push_back({
            {"name", reg.device->GetName()},
            {"start", std::format("0x{:04X}", reg.startAddress)},
            {"end", std::format("0x{:04X}", reg.endAddress)}
        });
    }
    return busArray;
}

nlohmann::json CartridgeExporter::GenerateManifest(const AppState& state,
                                                   std::string_view name,
                                                   std::string_view author,
                                                   std::string_view description,
                                                   std::string_view version,
                                                   int sidModel) {
    nlohmann::json manifest;
    manifest["version"] = "2.2";
    manifest["metadata"] = {
        {"name", name},
        {"author", author},
        {"description", description},
        {"version", version},
        {"type", "rom"}
    };
    manifest["rom"] = "rom.bin";
    const auto& cart = state.backend ? state.backend->GetCartridge() : emptyCart;
    if (cart.loaded && !cart.vramData.empty()) {
        manifest["vram"] = "vram.bin";
    }
    manifest["config"] = {
        {"target_ips", state.emulation.instructionsPerFrame},
        {"gpu_enabled", state.emulation.gpuEnabled},
        {"cycle_accurate", state.emulation.cycleAccurate},
        {"sid_enabled", state.backend ? state.backend->GetSID().IsSoundEnabled() : true},
        {"sid_model", sidModel == 0 ? "6581" : "8580"},
        {"esp_enabled", state.emulation.espEnabled},
        {"sd_enabled", state.emulation.sdEnabled}
    };
    manifest["bus"] = BuildBusJson(state);
    return manifest;
}

bool CartridgeExporter::ExportCartridgeToFile(const AppState& state,
                                              const std::string& manifestStr,
                                              const std::string& outPath) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (mz_zip_writer_init_file(&zip, outPath.c_str(), 0) == MZ_FALSE) {
        return false;
    }

    PopulateZipArchive(zip, state, manifestStr);
    mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    return true;
}

std::expected<std::vector<uint8_t>, std::string> CartridgeExporter::BuildCartridgeZipBytes(
    const AppState& state, const std::string& manifestStr) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (mz_zip_writer_init_heap(&zip, 0, 0) == MZ_FALSE) {
        return std::unexpected("Failed to initialize in-memory ZIP writer.");
    }

    PopulateZipArchive(zip, state, manifestStr);
    void* bufPtr = nullptr;
    size_t bufSize = 0;
    if (mz_zip_writer_finalize_heap_archive(&zip, &bufPtr, &bufSize) == MZ_FALSE || bufPtr == nullptr) {
        mz_zip_writer_end(&zip);
        return std::unexpected("Failed to finalize in-memory cartridge ZIP.");
    }

    const auto* bytePtr = static_cast<const uint8_t*>(bufPtr);
    std::vector<uint8_t> zipBytes(bytePtr, bytePtr + bufSize);
    mz_free(bufPtr);
    mz_zip_writer_end(&zip);
    if (zipBytes.empty()) {
        return std::unexpected("Generated cartridge ZIP is empty.");
    }
    return zipBytes;
}

std::expected<std::string, std::string> CartridgeExporter::BuildCartridgeShareUrl(
    const AppState& state, const std::string& manifestStr) {
    auto zipBytes = BuildCartridgeZipBytes(state, manifestStr);
    if (!zipBytes) {
        return std::unexpected(zipBytes.error());
    }

    const auto origSize = static_cast<uint32_t>(zipBytes->size());
    const mz_ulong bound = mz_compressBound(origSize);
    std::vector<uint8_t> compressed(4 + bound);
    compressed[0] = static_cast<uint8_t>(origSize & 0xFF);
    compressed[1] = static_cast<uint8_t>((origSize >> 8) & 0xFF);
    compressed[2] = static_cast<uint8_t>((origSize >> 16) & 0xFF);
    compressed[3] = static_cast<uint8_t>((origSize >> 24) & 0xFF);

    mz_ulong compSize = bound;
    if (mz_compress(compressed.data() + 4, &compSize, zipBytes->data(), origSize) != MZ_OK) {
        return std::unexpected("Failed to compress cartridge archive.");
    }
    compressed.resize(4 + compSize);

    return "https://manufloso.dev/65c02-SIM/#code=" + Base64UrlEncode(compressed.data(), compressed.size());
}

}  // namespace Control
