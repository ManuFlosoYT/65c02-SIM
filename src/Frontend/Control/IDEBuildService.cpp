#include "Frontend/Control/IDEBuildService.h"

#include <bit>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/StorageScriptController.h"
#include "Frontend/Control/SymbolLoaderService.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace Control {

namespace {

bool WriteBinaryFile(const std::filesystem::path& path, const std::vector<uint8_t>& data) {
    if (data.empty()) {
        return false;
    }
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out.write(std::bit_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

bool LoadBuiltSymbols(ROMState& rom,
                      Backend::IEmulatorBackend* backend,
                      const IDEState& ide,
                      BuildResult& result,
                      bool searchDbgFallback) {
    if (result.symbols.IsLoaded()) {
        rom.symbols = std::move(result.symbols);
        SymbolLoaderService::SyncToBackend(rom, backend);
        return true;
    }

    std::error_code ec;
    if (!result.symbolFile.empty() && std::filesystem::exists(result.symbolFile, ec)) {
        rom.symbols.Clear();
        return SymbolLoaderService::LoadFromFile(rom, backend, result.symbolFile);
    }

    if (!searchDbgFallback || ide.currentFilePath.empty()) {
        return false;
    }

    const std::filesystem::path srcPath(ide.currentFilePath);
    const std::string stem = srcPath.stem().string();
    const std::filesystem::path appDataDir = Frontend::Platform::GetAppDataDirectory();
    const std::filesystem::path sdkDir = SDKInstaller::GetSDKDir();
    const std::vector<std::filesystem::path> dbgCandidates = {
        srcPath.parent_path() / (stem + ".dbg"),
        srcPath.parent_path() / "build" / (stem + ".dbg"),
        srcPath.parent_path().parent_path() / "build" / (stem + ".dbg"),
        std::filesystem::path("output/rom") / (stem + ".dbg"),
        std::filesystem::path("sdk/src/build") / (stem + ".dbg"),
        appDataDir / "output/rom" / (stem + ".dbg"),
        appDataDir / "sdk/src/build" / (stem + ".dbg"),
        sdkDir / "rom" / (stem + ".dbg"),
        sdkDir / "sdk/src/build" / (stem + ".dbg")
    };

    for (const auto& candidate : dbgCandidates) {
        if (std::filesystem::exists(candidate, ec)) {
            if (SymbolLoaderService::LoadFromFile(rom, backend, candidate.string())) {
                return true;
            }
        }
    }
    return false;
}

std::expected<BuildDeployResult, BuildDeployError> DeployMicroDosApp(IDEState& ide,
                                                                     ROMState& rom,
                                                                     Backend::IEmulatorBackend* backend,
                                                                     StorageScriptController& storage,
                                                                     BuildResult& result) {
    const std::filesystem::path filePath(ide.currentFilePath);
    std::string appName = filePath.stem().string();
    if (appName.empty()) {
        appName = "app";
    }

    const std::filesystem::path fallbackAppsDir =
        Frontend::Platform::GetAppDataDirectory() / "output" / "apps";
    std::filesystem::path appsDir = "output/apps";
    std::error_code ec;
    std::filesystem::create_directories(appsDir, ec);
    bool usedFallback = false;
    if (ec) {
        appsDir = fallbackAppsDir;
        usedFallback = true;
        ec.clear();
        std::filesystem::create_directories(appsDir, ec);
    }

    std::filesystem::path targetAppPath = appsDir / (appName + ".app");
    bool written = WriteBinaryFile(targetAppPath, result.binary);
    if (!written && !usedFallback) {
        appsDir = fallbackAppsDir;
        ec.clear();
        std::filesystem::create_directories(appsDir, ec);
        targetAppPath = appsDir / (appName + ".app");
        written = WriteBinaryFile(targetAppPath, result.binary);
    }

    const std::string targetApp = targetAppPath.string();
    if (!written) {
        const std::string err = "Failed to write MicroDOS app: " + targetApp;
        ide.outputLog += "\n" + err;
        return std::unexpected(BuildDeployError{.message = err, .diagnostics = std::move(result.diagnostics)});
    }

    LoadBuiltSymbols(rom, backend, ide, result, false);
    ide.outputLog += "\nMicroDOS app built successfully: " + targetApp;

    bool synced = false;
    storage.MutateSDCardSafely([&synced](Hardware::SDCard& sd) {
        if (sd.IsMounted() && sd.IsFolderMount()) {
            sd.SyncFromHost();
            synced = true;
        }
    });
    if (synced) {
        ide.outputLog += "\nSD Card synchronized with host folder.";
    }

    return BuildDeployResult{
        .isMicroDosApp = true,
        .artifactPath = targetApp,
        .loadedSymbolCount = rom.symbols.GetSymbolCount(),
        .diagnostics = std::move(result.diagnostics),
    };
}

std::expected<BuildDeployResult, BuildDeployError> DeployRomBinary(IDEState& ide,
                                                                   ROMState& rom,
                                                                   EmulationState& emulation,
                                                                   Backend::IEmulatorBackend* backend,
                                                                   RomCartridgeController& romCartridge,
                                                                   BuildResult& result) {
    emulation.gpuEnabled = result.hardware.gpu;
    emulation.espEnabled = result.hardware.net;
    emulation.sdEnabled = result.hardware.sd;

    if (backend != nullptr) {
        backend->Pause();
        backend->ClearCartridge();
        backend->SetGPUEnabled(result.hardware.gpu);
        backend->GetSID().EnableSound(result.hardware.sid);
        backend->SetSIDEnabled(result.hardware.sid);
        backend->SetESPEnabled(result.hardware.net);
        backend->SetSDEnabled(result.hardware.sd);
    }

    if (!romCartridge.LoadRomOrCartridge("compiled.bin", result.binary, false, false)) {
        const std::string err = (backend != nullptr && backend->HasError() && !backend->GetLastError().empty())
                                    ? backend->GetLastError()
                                    : "Failed to load compiled ROM into emulator.";
        ide.outputLog += "\nEmulator Load Error: " + err;
        return std::unexpected(BuildDeployError{.message = err, .diagnostics = std::move(result.diagnostics)});
    }

    const bool symbolsLoaded = LoadBuiltSymbols(rom, backend, ide, result, true);
    if (symbolsLoaded) {
        ide.outputLog += "\nLoaded " + std::to_string(rom.symbols.GetSymbolCount()) +
                         " debug symbols into Disassembly.";
    }

    if (backend != nullptr) {
        backend->ClearProfiler();
        backend->Resume();
    }
    ide.outputLog += "\nSuccessfully loaded to emulator and Reset.";

    return BuildDeployResult{
        .isMicroDosApp = false,
        .artifactPath = "compiled.bin",
        .loadedSymbolCount = rom.symbols.GetSymbolCount(),
        .diagnostics = std::move(result.diagnostics),
    };
}

}  // namespace

BuildResult IDEBuildService::CompileCurrentFile(IDEState& ide) {
    CompilerFrontend::BuildType type = CompilerFrontend::BuildType::C;
    if (ide.mode == IDEMode::ASM) {
        type = CompilerFrontend::BuildType::Assembly;
    } else if (ide.mode == IDEMode::MicroDOS) {
        type = CompilerFrontend::BuildType::MicroDOS;
    }

    auto result = CompilerFrontend::Compile(type, ide.code, ide.currentFilePath);
    ide.outputLog = result.log;
    return result;
}

std::expected<BuildDeployResult, BuildDeployError> IDEBuildService::CompileAndDeploy(
    IDEState& ide,
    ROMState& rom,
    EmulationState& emulation,
    Backend::IEmulatorBackend* backend,
    RomCartridgeController& romCartridge,
    StorageScriptController& storage) {
    if (ide.currentFilePath.empty()) {
        const std::string err = "Error: Please save your file before compiling.";
        ide.outputLog = err;
        return std::unexpected(BuildDeployError{.message = err, .diagnostics = {}});
    }

    auto result = CompileCurrentFile(ide);
    if (!result.success || result.binary.empty()) {
        return std::unexpected(
            BuildDeployError{.message = result.log, .diagnostics = std::move(result.diagnostics)});
    }

    if (ide.mode == IDEMode::MicroDOS) {
        return DeployMicroDosApp(ide, rom, backend, storage, result);
    }
    return DeployRomBinary(ide, rom, emulation, backend, romCartridge, result);
}

std::expected<ExportCompileResult, BuildDeployError> IDEBuildService::CompileForExport(IDEState& ide) {
    if (ide.currentFilePath.empty()) {
        const std::string err = "Error: Please save your file before compiling.";
        ide.outputLog = err;
        return std::unexpected(BuildDeployError{.message = err, .diagnostics = {}});
    }

    auto result = CompileCurrentFile(ide);
    if (!result.success || result.binary.empty()) {
        return std::unexpected(
            BuildDeployError{.message = result.log, .diagnostics = std::move(result.diagnostics)});
    }

    ide.exportBinary = std::move(result.binary);
    const bool isMicroDosApp = (ide.mode == IDEMode::MicroDOS);
    ide.outputLog += isMicroDosApp
                         ? "\nCompilation successful. Choose where to save the .app file."
                         : "\nCompilation successful. Choose where to save the .bin file.";
    return ExportCompileResult{
        .isMicroDosApp = isMicroDosApp,
        .diagnostics = std::move(result.diagnostics),
    };
}

std::expected<std::string, std::string> IDEBuildService::ExportArtifact(const IDEState& ide,
                                                                        const std::string& path,
                                                                        bool isMicroDosApp) {
    const char* kind = isMicroDosApp ? "app" : "binary";
    if (!WriteBinaryFile(path, ide.exportBinary)) {
        return std::unexpected(std::string("Failed to export ") + kind + " to " + path);
    }
    return std::string("Exported ") + kind + " to " + path;
}

}  // namespace Control
