#include "Frontend/Compiler/CompilerFrontend.h"

#include <string>
#include <vector>

std::vector<CompilerFrontend::Diagnostic> CompilerFrontend::ParseDiagnostics(const std::string& /*log*/) {
    return {};
}

CompilerFrontend::BuildResult CompilerFrontend::Compile(BuildType /*type*/,
                                                        const std::string& /*code*/,
                                                        const std::string& /*sourceName*/) {
    BuildResult res;
    res.log = "Compiler is not available in WebAssembly builds.\n";
    return res;
}

int CompilerFrontend::RunCommand(const std::string& /*cmd*/, std::string& output) {
    output = "Compiler is not available in WebAssembly builds.\n";
    return -1;
}

bool CompilerFrontend::LoadELF(Control::SymbolTable& /*table*/, const std::string& /*elfPath*/) {
    return false;
}

std::string CompilerFrontend::GenerateLinkerScript(const std::string& /*code*/) {
    return {};
}

std::string CompilerFrontend::GenerateAppLinkerScript() {
    return {};
}
