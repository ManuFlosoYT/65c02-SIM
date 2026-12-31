#pragma once

#include <string>
#include <string_view>

namespace Control {

class SymbolTable;

class DbgFormatParser {
public:
    static bool ParseFile(const std::string& path, SymbolTable& table);
    static void ProcessRecord(SymbolTable& table, std::string_view type, std::string_view attrString);
};

} // namespace Control
