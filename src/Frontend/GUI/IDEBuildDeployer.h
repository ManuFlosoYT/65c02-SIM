#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

#include "Frontend/Compiler/CompilerFrontend.h"

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace GUI {

class IDEDocumentStore;

struct BuildDeployResult {
    bool isMicroDosApp = false;
    std::string artifactPath;
    size_t loadedSymbolCount = 0;
    std::vector<CompilerFrontend::Diagnostic> diagnostics;
};

class IDEBuildService {
public:
    [[nodiscard]] static std::expected<void, std::string> SaveCurrentFileForCompile(Control::AppState& state,
                                                                                    IDEDocumentStore& docs);

    [[nodiscard]] static CompilerFrontend::BuildResult CompileCurrentFile(Control::AppState& state,
                                                                          IDEDocumentStore& docs);

    [[nodiscard]] static std::expected<BuildDeployResult, std::string> CompileAndRun(
        Control::AppState& state,
        Control::SessionController& session,
        IDEDocumentStore& docs);

    [[nodiscard]] static std::expected<bool, std::string> CompileForExport(Control::AppState& state,
                                                                           IDEDocumentStore& docs);

    [[nodiscard]] static std::expected<std::string, std::string> ExportArtifact(
        const Control::AppState& state,
        const std::string& path,
        bool isMicroDosApp);
};

}  // namespace GUI
