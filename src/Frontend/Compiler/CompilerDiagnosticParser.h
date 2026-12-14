#pragma once
#include <string>
#include <vector>
#include "CompilerTypes.h"

class CompilerDiagnosticParser {
public:
    static std::vector<Diagnostic> ParseDiagnostics(const std::string& log);
    static bool IsSizeOverflowError(const std::string& log);
};
