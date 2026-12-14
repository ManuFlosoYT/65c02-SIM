#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

#include "Frontend/Compiler/CompilerTypes.h"

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

struct EmulationState;
struct IDEState;
struct ROMState;
class RomCartridgeController;
class StorageScriptController;

struct BuildDeployResult {
    bool isMicroDosApp = false;
    std::string artifactPath;
    size_t loadedSymbolCount = 0;
    std::vector<Diagnostic> diagnostics;
};

struct BuildDeployError {
    std::string message;
    std::vector<Diagnostic> diagnostics;
};

struct ExportCompileResult {
    bool isMicroDosApp = false;
    std::vector<Diagnostic> diagnostics;
};

class IDEBuildService {
public:
    [[nodiscard]] static BuildResult CompileCurrentFile(IDEState& ide);

    [[nodiscard]] static std::expected<BuildDeployResult, BuildDeployError> CompileAndDeploy(
        IDEState& ide,
        ROMState& rom,
        EmulationState& emulation,
        Backend::IEmulatorBackend* backend,
        RomCartridgeController& romCartridge,
        StorageScriptController& storage);

    [[nodiscard]] static std::expected<ExportCompileResult, BuildDeployError> CompileForExport(IDEState& ide);

    [[nodiscard]] static std::expected<std::string, std::string> ExportArtifact(
        const IDEState& ide,
        const std::string& path,
        bool isMicroDosApp);
};

}  // namespace Control
