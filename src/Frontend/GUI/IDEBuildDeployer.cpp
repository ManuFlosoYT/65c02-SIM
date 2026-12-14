#include "Frontend/GUI/IDEBuildDeployer.h"

#include <bit>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SDKInstaller.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/Control/SymbolLoaderService.h"
#include "Frontend/GUI/IDEDocumentController.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace GUI {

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

bool LoadBuiltSymbols(Control::AppState& state,
                      CompilerFrontend::BuildResult& result,
                      bool searchDbgFallback) {
    if (result.symbols.IsLoaded()) {
        state.rom.symbols = std::move(result.symbols);
        Control::SymbolLoaderService::SyncToBackend(state);
        return true;
    }

    std::error_code ec;
    if (!result.symbolFile.empty() && std::filesystem::exists(result.symbolFile, ec)) {
        state.rom.symbols.Clear();
        return Control::SymbolLoaderService::LoadFromFile(state, result.symbolFile);
    }

    if (!searchDbgFallback || state.ide.currentFilePath.empty()) {
        return false;
    }

    const std::filesystem::path srcPath(state.ide.currentFilePath);
    const std::string stem = srcPath.stem().string();
    const std::filesystem::path appDataDir = Frontend::Platform::GetAppDataDirectory();
    const std::filesystem::path sdkDir = Control::SDKInstaller::GetSDKDir();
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
            if (Control::SymbolLoaderService::LoadFromFile(state, candidate.string())) {
                return true;
            }
        }
    }
    return false;
}

std::expected<BuildDeployResult, std::string> DeployMicroDosApp(Control::AppState& state,
                                                                CompilerFrontend::BuildResult& result) {
    const std::filesystem::path filePath(state.ide.currentFilePath);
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
        state.ide.outputLog += "\n" + err;
        return std::unexpected(err);
    }

    LoadBuiltSymbols(state, result, false);
    state.ide.outputLog += "\nMicroDOS app built successfully: " + targetApp;
    if (state.backend && state.backend->GetSDCard().IsMounted() && state.backend->GetSDCard().IsFolderMount()) {
        state.backend->GetSDCard().SyncFromHost();
        state.ide.outputLog += "\nSD Card synchronized with host folder.";
    }

    return BuildDeployResult{
        .isMicroDosApp = true,
        .artifactPath = targetApp,
        .loadedSymbolCount = state.rom.symbols.GetSymbolCount(),
        .diagnostics = std::move(result.diagnostics),
    };
}

std::expected<BuildDeployResult, std::string> DeployRomBinary(Control::AppState& state,
                                                              Control::SessionController& session,
                                                              CompilerFrontend::BuildResult& result) {
    if (!state.backend && !session.CreateBackend(state.cachedSidSampleRate)) {
        const std::string err = "Failed to create emulator backend.";
        state.ide.outputLog += "\n" + err;
        return std::unexpected(err);
    }

    state.backend->Pause();
    state.backend->SetCartridge(Core::Cartridge{});
    state.emulation.gpuEnabled = result.hardware.gpu;
    state.backend->SetGPUEnabled(result.hardware.gpu);
    state.backend->GetSID().EnableSound(result.hardware.sid);
    state.backend->SetSIDEnabled(result.hardware.sid);
    state.emulation.espEnabled = result.hardware.net;
    state.backend->SetESPEnabled(result.hardware.net);
    state.emulation.sdEnabled = result.hardware.sd;
    state.backend->SetSDEnabled(result.hardware.sd);

    if (!session.LoadRomOrCartridge("compiled.bin", result.binary, false, false)) {
        const std::string err = state.lastBackendError.summary.empty()
                                    ? "Unknown error loading compiled ROM."
                                    : state.lastBackendError.summary;
        state.ide.outputLog += "\nEmulator Load Error: " + err;
        return std::unexpected(err);
    }

    const bool symbolsLoaded = LoadBuiltSymbols(state, result, true);
    if (symbolsLoaded) {
        state.ide.outputLog += "\nLoaded " + std::to_string(state.rom.symbols.GetSymbolCount()) +
                               " debug symbols into Disassembly.";
    }

    state.backend->SetGPUEnabled(state.emulation.gpuEnabled);
    state.backend->ClearProfiler();
    state.backend->Resume();
    state.ide.outputLog += "\nSuccessfully loaded to emulator and Reset.";

    return BuildDeployResult{
        .isMicroDosApp = false,
        .artifactPath = "compiled.bin",
        .loadedSymbolCount = state.rom.symbols.GetSymbolCount(),
        .diagnostics = std::move(result.diagnostics),
    };
}

}  // namespace

std::expected<void, std::string> IDEBuildService::SaveCurrentFileForCompile(Control::AppState& state,
                                                                            IDEDocumentStore& docs) {
    state.ide.outputLog.clear();
    IDETab* activeTab = docs.ActiveEditableTab();
    if (activeTab == nullptr) {
        const std::string err = "Error: No active source file to compile.";
        state.ide.outputLog = err;
        return std::unexpected(err);
    }

    state.ide.code = IDEDocumentStore::GetSanitizedTabCode(*activeTab);
    state.ide.currentFilePath = activeTab->filePath;
    if (state.ide.currentFilePath.empty()) {
        const std::string err = "Error: Please save your file before compiling.";
        state.ide.outputLog = err;
        return std::unexpected(err);
    }

    std::ofstream fileOut(state.ide.currentFilePath);
    if (!fileOut) {
        const std::string err = "Error: Failed to auto-save file before compiling.";
        state.ide.outputLog = err;
        return std::unexpected(err);
    }
    fileOut << state.ide.code;
    return {};
}

CompilerFrontend::BuildResult IDEBuildService::CompileCurrentFile(Control::AppState& state,
                                                                    IDEDocumentStore& docs) {
    CompilerFrontend::BuildType type = CompilerFrontend::BuildType::C;
    if (state.ide.mode == Control::IDEMode::ASM) {
        type = CompilerFrontend::BuildType::Assembly;
    } else if (state.ide.mode == Control::IDEMode::MicroDOS) {
        type = CompilerFrontend::BuildType::MicroDOS;
    }

    auto result = CompilerFrontend::Compile(type, state.ide.code, state.ide.currentFilePath);
    state.ide.outputLog = result.log;
    docs.ApplyDiagnosticsToTabs(result.diagnostics);
    if (!result.success && !result.diagnostics.empty()) {
        docs.JumpToDiagnostic(result.diagnostics.front());
    }
    return result;
}

std::expected<BuildDeployResult, std::string> IDEBuildService::CompileAndRun(
    Control::AppState& state,
    Control::SessionController& session,
    IDEDocumentStore& docs) {
    if (const auto saveRes = SaveCurrentFileForCompile(state, docs); !saveRes.has_value()) {
        return std::unexpected(saveRes.error());
    }

    auto result = CompileCurrentFile(state, docs);
    if (!result.success || result.binary.empty()) {
        return std::unexpected(result.log);
    }

    if (state.ide.mode == Control::IDEMode::MicroDOS) {
        return DeployMicroDosApp(state, result);
    }
    return DeployRomBinary(state, session, result);
}

std::expected<bool, std::string> IDEBuildService::CompileForExport(Control::AppState& state,
                                                                   IDEDocumentStore& docs) {
    if (const auto saveRes = SaveCurrentFileForCompile(state, docs); !saveRes.has_value()) {
        return std::unexpected(saveRes.error());
    }

    auto result = CompileCurrentFile(state, docs);
    if (!result.success || result.binary.empty()) {
        return std::unexpected(result.log);
    }

    state.ide.exportBinary = std::move(result.binary);
    const bool isMicroDosApp = (state.ide.mode == Control::IDEMode::MicroDOS);
    state.ide.outputLog += isMicroDosApp
                               ? "\nCompilation successful. Choose where to save the .app file."
                               : "\nCompilation successful. Choose where to save the .bin file.";
    return isMicroDosApp;
}

std::expected<std::string, std::string> IDEBuildService::ExportArtifact(const Control::AppState& state,
                                                                        const std::string& path,
                                                                        bool isMicroDosApp) {
    const char* kind = isMicroDosApp ? "app" : "binary";
    if (!WriteBinaryFile(path, state.ide.exportBinary)) {
        return std::unexpected(std::string("Failed to export ") + kind + " to " + path);
    }
    return std::string("Exported ") + kind + " to " + path;
}

}  // namespace GUI
