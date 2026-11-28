#include "Hardware/Core/DbgFormatParser.h"
#include "Hardware/Core/SymbolTable.h"
#include <charconv>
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
    while (!strVal.empty() && (strVal.front() == ' ' || strVal.front() == '\t')) {
        strVal.remove_prefix(1);
    }
    if (strVal.empty()) {
        return def;
    }
    int base = 10;
    if (strVal.size() > 2 && strVal[0] == '0' && (strVal[1] == 'x' || strVal[1] == 'X')) {
        strVal.remove_prefix(2);
        base = 16;
    }
    int result = def;
    auto [ptr, ec] = std::from_chars(strVal.data(), strVal.data() + strVal.size(), result, base);
    return ec == std::errc{} ? result : def;
}

unsigned int ParseUIntDef(std::string_view strVal, unsigned int def = 0) {
    while (!strVal.empty() && (strVal.front() == ' ' || strVal.front() == '\t')) {
        strVal.remove_prefix(1);
    }
    if (strVal.empty()) {
        return def;
    }
    int base = 10;
    if (strVal.size() > 2 && strVal[0] == '0' && (strVal[1] == 'x' || strVal[1] == 'X')) {
        strVal.remove_prefix(2);
        base = 16;
    }
    unsigned int result = def;
    auto [ptr, ec] = std::from_chars(strVal.data(), strVal.data() + strVal.size(), result, base);
    return ec == std::errc{} ? result : def;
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

std::unordered_map<std::string, std::string> DbgFormatParser::ParseAttributes(const std::string& attrString) {
    std::unordered_map<std::string, std::string> attrs;
    ForEachAttribute(attrString, [&attrs](std::string_view key, std::string_view val) {
        attrs.emplace(std::string(key), std::string(val));
    });
    return attrs;
}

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
        const unsigned int id = fileObj.id;
        table.files.insert_or_assign(id, std::move(fileObj));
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
        const unsigned int id = symObj.id;
        table.syms.insert_or_assign(id, std::move(symObj));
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
        table.spans.insert_or_assign(spanObj.id, spanObj);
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
        const unsigned int id = lineObj.id;
        table.lines.insert_or_assign(id, std::move(lineObj));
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
        const unsigned int id = segObj.id;
        table.segs.insert_or_assign(id, std::move(segObj));
    }
}

void DbgFormatParser::ProcessRecord(SymbolTable& table, const std::string& type, std::unordered_map<std::string, std::string>& attrs) {
    if (type == "file") {
        DbgFile fileObj;
        fileObj.id = ParseUIntDef(attrs["id"]);
        fileObj.name = std::move(attrs["name"]);
        fileObj.size = ParseUIntDef(attrs["size"]);
        const unsigned int id = fileObj.id;
        table.files.insert_or_assign(id, std::move(fileObj));
    } else if (type == "sym") {
        DbgSym symObj;
        symObj.id = ParseUIntDef(attrs["id"]);
        symObj.name = std::move(attrs["name"]);
        symObj.addrsize = std::move(attrs["addrsize"]);
        symObj.typeId = ParseIntDef(attrs["type"]);
        symObj.scopeId = ParseIntDef(attrs["scope"]);
        symObj.defLineId = ParseIntDef(attrs["def"]);
        symObj.val = ParseIntDef(attrs["val"]);
        symObj.segId = ParseIntDef(attrs["seg"]);
        const unsigned int id = symObj.id;
        table.syms.insert_or_assign(id, std::move(symObj));
    } else if (type == "span") {
        DbgSpan spanObj;
        spanObj.id = ParseUIntDef(attrs["id"]);
        spanObj.segId = ParseUIntDef(attrs["seg"]);
        spanObj.start = ParseUIntDef(attrs["start"]);
        spanObj.size = ParseUIntDef(attrs["size"]);
        table.spans.insert_or_assign(spanObj.id, spanObj);
    } else if (type == "line") {
        DbgLine lineObj;
        lineObj.id = ParseUIntDef(attrs["id"]);
        lineObj.fileId = ParseUIntDef(attrs["file"]);
        lineObj.line = ParseUIntDef(attrs["line"]);
        
        const std::string& spanStr = attrs["span"];
        if (!spanStr.empty()) {
            ParseSpanIds(spanStr, lineObj.spanIds);
        }
        const unsigned int id = lineObj.id;
        table.lines.insert_or_assign(id, std::move(lineObj));
    } else if (type == "seg") {
        DbgSeg segObj;
        segObj.id = ParseUIntDef(attrs["id"]);
        segObj.name = std::move(attrs["name"]);
        segObj.start = ParseUIntDef(attrs["start"]);
        segObj.size = ParseUIntDef(attrs["size"]);
        segObj.addrsize = std::move(attrs["addrsize"]);
        segObj.type = std::move(attrs["type"]);
        const unsigned int id = segObj.id;
        table.segs.insert_or_assign(id, std::move(segObj));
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
        std::string_view attrsView = lineView.substr(splitPos + 1);
        while (!attrsView.empty() && (attrsView.front() == ' ' || attrsView.front() == '\t')) {
            attrsView.remove_prefix(1);
        }
        ProcessRecord(table, type, attrsView);
    }

    table.addrToSymId.reserve(table.syms.size());
    table.nameToSymId.reserve(table.syms.size());
    for (const auto& [symId, sym] : table.syms) {
        if (sym.val >= 0 && !sym.name.empty() && sym.name[0] != '@') {
            table.addrToSymId[static_cast<uint16_t>(sym.val)] = symId;
        }
        if (!sym.name.empty()) {
            table.nameToSymId[sym.name] = symId;
        }
    }

    for (const auto& [lineId, dbgLine] : table.lines) {
        for (unsigned int spanId : dbgLine.spanIds) {
            auto itSpan = table.spans.find(spanId);
            if (itSpan != table.spans.end()) {
                auto itSeg = table.segs.find(itSpan->second.segId);
                if (itSeg != table.segs.end()) {
                    auto absAddr = static_cast<uint16_t>(itSeg->second.start + itSpan->second.start);
                    table.addrToLineId[absAddr] = lineId;
                }
            }
        }
    }

    table.loaded = true;
    return true;
}

} // namespace Control
