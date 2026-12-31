#include "Frontend/Control/CartridgeExporter.h"

#include <miniz.h>
#include <cstring>
#include <filesystem>
#include <format>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/SharePayloadCodec.h"
#include "Hardware/Core/Logger.h"

namespace Control {

namespace {
const Core::Cartridge emptyCart;

void PopulateZipArchive(mz_zip_archive& zip,
                        const Backend::IEmulatorBackend* backend,
                        const ROMState& rom,
                        const std::string& manifestStr) {
    mz_zip_writer_add_mem(&zip, "manifest.json", manifestStr.data(), manifestStr.size(), MZ_BEST_COMPRESSION);

    const auto& cart = backend != nullptr ? backend->GetCartridge() : emptyCart;
    if (cart.loaded && !cart.romData.empty()) {
        mz_zip_writer_add_mem(&zip, "rom.bin", cart.romData.data(), cart.romData.size(), MZ_BEST_COMPRESSION);
    } else if (!rom.data.empty()) {
        mz_zip_writer_add_mem(&zip, "rom.bin", rom.data.data(), rom.data.size(), MZ_BEST_COMPRESSION);
    } else if (!rom.bin.empty() && std::filesystem::exists(rom.bin)) {
        mz_zip_writer_add_file(&zip, "rom.bin", rom.bin.c_str(), nullptr, 0, MZ_BEST_COMPRESSION);
    }

    if (cart.loaded && !cart.vramData.empty()) {
        mz_zip_writer_add_mem(&zip, "vram.bin", cart.vramData.data(), cart.vramData.size(), MZ_BEST_COMPRESSION);
    }

    if (backend != nullptr && backend->GetSDCard().IsMounted()) {
        const std::string sdPath = backend->GetSDCard().GetMountedPath();
        if (!mz_zip_writer_add_file(&zip, "sdcard.img", sdPath.c_str(), nullptr, 0, MZ_BEST_COMPRESSION)) {
            Core::Logger::Warn("Warning: Could not read mounted SD Card file for export: {}", sdPath);
        }
    }
}

}  // namespace

nlohmann::json CartridgeExporter::BuildBusJson(const Backend::IEmulatorBackend* backend) {
    auto busArray = nlohmann::json::array();
    if (backend == nullptr) {
        return busArray;
    }
    for (const auto& reg : backend->GetMem().GetRegisteredDevices()) {
        if (reg.isVirtual || reg.device == nullptr) {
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

nlohmann::json CartridgeExporter::GenerateManifest(const Backend::IEmulatorBackend* backend,
                                                   const EmulationState& emulation,
                                                   std::string_view name,
                                                   std::string_view author,
                                                   std::string_view description,
                                                   std::string_view version,
                                                   Hardware::SIDModel sidModel) {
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
    const auto& cart = backend != nullptr ? backend->GetCartridge() : emptyCart;
    if (cart.loaded && !cart.vramData.empty()) {
        manifest["vram"] = "vram.bin";
    }
    manifest["config"] = {
        {"target_ips", emulation.instructionsPerFrame},
        {"gpu_enabled", emulation.gpuEnabled},
        {"cycle_accurate", emulation.cycleAccurate},
        {"sid_enabled", backend != nullptr ? backend->GetSID().IsSoundEnabled() : true},
        {"sid_model", sidModel == Hardware::SIDModel::MOS6581 ? "6581" : "8580"},
        {"esp_enabled", emulation.espEnabled},
        {"sd_enabled", emulation.sdEnabled}
    };
    manifest["bus"] = BuildBusJson(backend);
    return manifest;
}

bool CartridgeExporter::ExportCartridgeToFile(const Backend::IEmulatorBackend* backend,
                                              const ROMState& rom,
                                              const std::string& manifestStr,
                                              const std::string& outPath) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (mz_zip_writer_init_file(&zip, outPath.c_str(), 0) == MZ_FALSE) {
        return false;
    }

    PopulateZipArchive(zip, backend, rom, manifestStr);
    mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    return true;
}

std::expected<std::vector<uint8_t>, std::string> CartridgeExporter::BuildCartridgeZipBytes(
    const Backend::IEmulatorBackend* backend,
    const ROMState& rom,
    const std::string& manifestStr) {
    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (mz_zip_writer_init_heap(&zip, 0, 0) == MZ_FALSE) {
        return std::unexpected("Failed to initialize in-memory ZIP writer.");
    }

    PopulateZipArchive(zip, backend, rom, manifestStr);
    void* bufPtr = nullptr;
    size_t bufSize = 0;
    if (mz_zip_writer_finalize_heap_archive(&zip, &bufPtr, &bufSize) == MZ_FALSE || bufPtr == nullptr) {
        mz_zip_writer_end(&zip);
        return std::unexpected("Failed to finalize in-memory cartridge ZIP.");
    }
    if (bufSize == 0) {
        mz_free(bufPtr);
        mz_zip_writer_end(&zip);
        return std::unexpected("Generated cartridge ZIP is empty.");
    }

    const auto* bytePtr = static_cast<const uint8_t*>(bufPtr);
    std::vector<uint8_t> zipBytes(bytePtr, bytePtr + bufSize);
    mz_free(bufPtr);
    mz_zip_writer_end(&zip);
    return zipBytes;
}

std::expected<std::string, std::string> CartridgeExporter::BuildCartridgeShareUrl(
    const Backend::IEmulatorBackend* backend,
    const ROMState& rom,
    const std::string& manifestStr) {
    const auto zipBytes = BuildCartridgeZipBytes(backend, rom, manifestStr);
    if (!zipBytes) {
        return std::unexpected(zipBytes.error());
    }

    const auto compressed = SharePayloadCodec::EncodeZlibWithSizeHeader(*zipBytes);
    if (!compressed) {
        return std::unexpected(compressed.error());
    }

    return "https://manufloso.dev/65c02-SIM/#code=" + SharePayloadCodec::Base64UrlEncode(*compressed);
}

}  // namespace Control
