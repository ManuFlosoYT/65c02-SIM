#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Hardware/Core/SymbolTable.h"

struct HardwareRequirements {
    bool gpu = false;
    bool sid = false;
    bool net = false;
    bool sd = false;
};

struct Diagnostic {
    std::string file;
    int line = 0;
    int column = 0;
    std::string message;
    bool isError = true;
};

struct BuildResult {
    bool success = false;
    std::string log;
    std::vector<uint8_t> binary;
    std::string symbolFile;
    std::string elfPath;
    Control::SymbolTable symbols;
    HardwareRequirements hardware;
    std::vector<Diagnostic> diagnostics;
};
