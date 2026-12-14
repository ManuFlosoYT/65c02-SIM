#pragma once
#include <string>
#include <vector>
#include "CompilerFrontend.h"

class CompilerDiagnosticParser {
public:
    static std::vector<CompilerFrontend::Diagnostic> ParseDiagnostics(const std::string& log);
    static bool IsSizeOverflowError(const std::string& log);
};
