#include "Hardware/Core/DbgFormatParser.h"
#include "Hardware/Core/ByteUtils.h"
#include "Hardware/Core/SymbolTable.h"
#include <cstdint>
#include <fstream>
#include <string_view>
#include <utility>

namespace Control {

namespace {

template <typename Fn>
void ForEachAttribute(std::string_view attrString, Fn&& fn) {
    size_t pos = 0;
    while (pos < attrString.size()) {
        size_t eqPos = attrString.find('=', pos);
        if (eqPos == std::string_view::npos) {
            break;
        }
        std::string_view key = attrString.substr(pos, eqPos - pos);
        pos = eqPos + 1;
        std::string_view val;
        if (pos < attrString.size() && attrString[pos] == '"') {
            pos++;
            size_t endQuote = attrString.find('"', pos);
            if (endQuote != std::string_view::npos) {
                val = attrString.substr(pos, endQuote - pos);
                pos = endQuote + 1;
                if (pos < attrString.size() && attrString[pos] == ',') {
                    pos++;
                }
            } else {
                val = attrString.substr(pos);
                pos = attrString.size();
            }
        } else {
            size_t commaPos = attrString.find(',', pos);
            if (commaPos != std::string_view::npos) {
                val = attrString.substr(pos, commaPos - pos);
                pos = commaPos + 1;
            } else {
                val = attrString.substr(pos);
                pos = attrString.size();
            }
        }
        fn(key, val);
    }
}

int ParseIntDef(std::string_view strVal, int def = -1) {
    return Hardware::ByteUtils::ParseInteger<int>(strVal, true, false).value_or(def);
}

unsigned int ParseUIntDef(std::string_view strVal, unsigned int def = 0) {
    return Hardware::ByteUtils::ParseInteger<unsigned int>(strVal, true, false).value_or(def);
}

void ParseSpanIds(std::string_view spanStr, std::vector<unsigned int>& outSpanIds) {
    size_t pos = 0;
    while (pos < spanStr.size()) {
        size_t plus = spanStr.find('+', pos);
        if (plus == std::string_view::npos) {
            plus = spanStr.size();
        }
        outSpanIds.push_back(ParseUIntDef(spanStr.substr(pos, plus - pos)));
        pos = plus + 1;
    }
}

}  // namespace

void DbgFormatParser::ProcessRecord(SymbolTable& table, std::string_view type, std::string_view attrString) {
    if (type == "file") {
        DbgFile fileObj;
        ForEachAttribute(attrString, [&fileObj](std::string_view key, std::string_view val) {
            if (key == "id") {
                fileObj.id = ParseUIntDef(val);
            } else if (key == "name") {
                fileObj.name.assign(val);
            } else if (key == "size") {
                fileObj.size = ParseUIntDef(val);
            }
        });
        table.AddFile(std::move(fileObj));
    } else if (type == "sym") {
        DbgSym symObj;
        ForEachAttribute(attrString, [&symObj](std::string_view key, std::string_view val) {
            if (key == "id") {
                symObj.id = ParseUIntDef(val);
            } else if (key == "name") {
                symObj.name.assign(val);
            } else if (key == "addrsize") {
                symObj.addrsize.assign(val);
            } else if (key == "type") {
                symObj.typeId = ParseIntDef(val);
            } else if (key == "scope") {
                symObj.scopeId = ParseIntDef(val);
            } else if (key == "def") {
                symObj.defLineId = ParseIntDef(val);
            } else if (key == "val") {
                symObj.val = ParseIntDef(val);
            } else if (key == "seg") {
                symObj.segId = ParseIntDef(val);
            }
        });
        table.AddSym(std::move(symObj));
    } else if (type == "span") {
        DbgSpan spanObj;
        ForEachAttribute(attrString, [&spanObj](std::string_view key, std::string_view val) {
            if (key == "id") {
                spanObj.id = ParseUIntDef(val);
            } else if (key == "seg") {
                spanObj.segId = ParseUIntDef(val);
            } else if (key == "start") {
                spanObj.start = ParseUIntDef(val);
            } else if (key == "size") {
                spanObj.size = ParseUIntDef(val);
            }
        });
        table.AddSpan(spanObj);
    } else if (type == "line") {
        DbgLine lineObj;
        ForEachAttribute(attrString, [&lineObj](std::string_view key, std::string_view val) {
            if (key == "id") {
                lineObj.id = ParseUIntDef(val);
            } else if (key == "file") {
                lineObj.fileId = ParseUIntDef(val);
            } else if (key == "line") {
                lineObj.line = ParseUIntDef(val);
            } else if (key == "span" && !val.empty()) {
                ParseSpanIds(val, lineObj.spanIds);
            }
        });
        table.AddLine(std::move(lineObj));
    } else if (type == "seg") {
        DbgSeg segObj;
        ForEachAttribute(attrString, [&segObj](std::string_view key, std::string_view val) {
            if (key == "id") {
                segObj.id = ParseUIntDef(val);
            } else if (key == "name") {
                segObj.name.assign(val);
            } else if (key == "start") {
                segObj.start = ParseUIntDef(val);
            } else if (key == "size") {
                segObj.size = ParseUIntDef(val);
            } else if (key == "addrsize") {
                segObj.addrsize.assign(val);
            } else if (key == "type") {
                segObj.type.assign(val);
            }
        });
        table.AddSeg(std::move(segObj));
    }
}

bool DbgFormatParser::ParseFile(const std::string& path, SymbolTable& table) {
    std::ifstream file(path);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty()) {
            continue;
        }
        if (line.back() == '\r') {
            line.pop_back();
            if (line.empty()) {
                continue;
            }
        }
        
        size_t splitPos = line.find('\t');
        if (splitPos == std::string::npos) {
            splitPos = line.find(' ');
        }
        if (splitPos == std::string::npos) {
            continue;
        }

        std::string_view lineView(line);
        std::string_view type = lineView.substr(0, splitPos);
        std::string_view attrsView = Hardware::ByteUtils::TrimLeadingSpaces(lineView.substr(splitPos + 1));
        ProcessRecord(table, type, attrsView);
    }

    table.RebuildIndicesFromParsed();
    table.MarkLoaded(true);
    return true;
}

} // namespace Control
