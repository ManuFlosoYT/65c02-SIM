#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "CompilerTypes.h"

class CompilerFrontend {
public:
    enum class BuildType : std::uint8_t {
        C,
        Assembly,
        MicroDOS
    };

    using HardwareRequirements = ::HardwareRequirements;
    using Diagnostic = ::Diagnostic;
    using BuildResult = ::BuildResult;

    static std::vector<Diagnostic> ParseDiagnostics(const std::string& log);

    static BuildResult Compile(BuildType type, const std::string& code, const std::string& sourceName = "test.c");
    static int RunCommand(const std::string& cmd,
                          std::string& output,
                          const std::filesystem::path& workingDir = {});
    static bool LoadELF(Control::SymbolTable& table, const std::string& elfPath);
};
