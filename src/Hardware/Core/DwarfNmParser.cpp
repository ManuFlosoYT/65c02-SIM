#include "Hardware/Core/DwarfNmParser.h"
#include "Hardware/Core/SymbolTable.h"
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Control {

namespace {

bool NextLine(std::string_view input, size_t& pos, std::string_view& outLine) {
    if (pos >= input.size()) {
        return false;
    }
    size_t nl = input.find('\n', pos);
    if (nl == std::string_view::npos) {
        outLine = input.substr(pos);
        pos = input.size();
    } else {
        outLine = input.substr(pos, nl - pos);
        pos = nl + 1;
    }
    if (!outLine.empty() && outLine.back() == '\r') {
        outLine.remove_suffix(1);
    }
    return true;
}

std::string_view NextToken(std::string_view& sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r')) {
        sv.remove_prefix(1);
    }
    if (sv.empty()) {
        return {};
    }
    size_t end = 0;
    while (end < sv.size() && sv[end] != ' ' && sv[end] != '\t' && sv[end] != '\r') {
        ++end;
    }
    std::string_view tok = sv.substr(0, end);
    sv.remove_prefix(end);
    return tok;
}

bool ParseUInt(std::string_view sv, unsigned int& out, int base = 10) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) {
        sv.remove_prefix(1);
    }
    if (sv.empty()) {
        return false;
    }
    if (base == 0) {
        if (sv.size() > 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
            sv.remove_prefix(2);
            base = 16;
        } else {
            base = 10;
        }
    }
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out, base);
    return ec == std::errc{};
}

bool ParseHex64(std::string_view sv, uint64_t& out) {
    if (sv.size() > 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
        sv.remove_prefix(2);
    }
    if (sv.empty()) {
        return false;
    }
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out, 16);
    return ec == std::errc{};
}

}  // namespace

bool DwarfNmParser::Parse(const std::string& debugLineOutput, const std::string& nmOutput, SymbolTable& table) {
    std::unordered_map<unsigned int, std::string> incDirs;
    std::unordered_map<unsigned int, std::string> unitFiles;
    std::unordered_map<unsigned int, unsigned int> unitFileDir;
    std::unordered_map<unsigned int, unsigned int> unitFileIdCache;
    std::unordered_map<std::string, unsigned int> pathToFileId;

    bool inTable = false;
    unsigned int curFileIdx = 0;

    struct LineEntry {
        unsigned int line = 0;
        unsigned int fileId = 0;
        uint16_t addr = 0;
        bool isEndSeq = false;
    };
    std::vector<LineEntry> entries;

    size_t pos = 0;
    std::string_view line;
    while (NextLine(debugLineOutput, pos, line)) {
        if (line.starts_with("debug_line[")) {
            incDirs.clear();
            unitFiles.clear();
            unitFileDir.clear();
            unitFileIdCache.clear();
            inTable = false;
        } else if (line.find("include_directories[") != std::string_view::npos) {
            size_t b1 = line.find('[');
            size_t b2 = line.find(']');
            size_t q1 = b2 != std::string_view::npos ? line.find('"', b2) : std::string_view::npos;
            size_t q2 = line.rfind('"');
            if (b1 != std::string_view::npos && b2 != std::string_view::npos && q1 != std::string_view::npos && q2 > q1) {
                unsigned int dirIdx = 0;
                if (ParseUInt(line.substr(b1 + 1, b2 - b1 - 1), dirIdx)) {
                    incDirs.insert_or_assign(dirIdx, std::string(line.substr(q1 + 1, q2 - q1 - 1)));
                }
            }
        } else if (line.find("file_names[") != std::string_view::npos) {
            size_t b1 = line.find('[');
            size_t b2 = line.find(']');
            if (b1 != std::string_view::npos && b2 != std::string_view::npos) {
                unsigned int idx = 0;
                if (ParseUInt(line.substr(b1 + 1, b2 - b1 - 1), idx)) {
                    curFileIdx = idx;
                }
            }
        } else if (line.find("name:") != std::string_view::npos && line.find("file_names") == std::string_view::npos) {
            size_t q1 = line.find('"');
            size_t q2 = line.rfind('"');
            if (q1 != std::string_view::npos && q2 > q1) {
                unitFiles.insert_or_assign(curFileIdx, std::string(line.substr(q1 + 1, q2 - q1 - 1)));
            }
        } else if (line.find("dir_index:") != std::string_view::npos) {
            size_t dirPos = line.find("dir_index:");
            unsigned int dirIdx = 0;
            if (ParseUInt(line.substr(dirPos + 10), dirIdx, 0)) {
                unitFileDir.insert_or_assign(curFileIdx, dirIdx);
            }
        } else if (line.find("Address ") != std::string_view::npos && line.find("Line ") != std::string_view::npos) {
            inTable = true;
        } else if (inTable) {
            if (line.empty()) {
                inTable = false;
                continue;
            }
            std::string_view rem = line;
            std::string_view addrStr = NextToken(rem);
            std::string_view lineTok = NextToken(rem);
            std::string_view colTok = NextToken(rem);
            std::string_view fIdxTok = NextToken(rem);
            unsigned int lineNum = 0;
            unsigned int colNum = 0;
            unsigned int fIdx = 0;
            if (!addrStr.empty() && ParseUInt(lineTok, lineNum) && ParseUInt(colTok, colNum) && ParseUInt(fIdxTok, fIdx)) {
                if (addrStr.size() >= 3 && addrStr[0] == '0' && (addrStr[1] == 'x' || addrStr[1] == 'X')) {
                    uint64_t fullAddr = 0;
                    if (ParseHex64(addrStr, fullAddr)) {
                        const bool isEnd = (rem.find("end_sequence") != std::string_view::npos);
                        unsigned int globalFid = 0;
                        if (auto itCached = unitFileIdCache.find(fIdx); itCached != unitFileIdCache.end()) {
                            globalFid = itCached->second;
                        } else {
                            std::string fPath;
                            if (auto itFile = unitFiles.find(fIdx); itFile != unitFiles.end()) {
                                fPath = itFile->second;
                            }
                            if (auto itDir = unitFileDir.find(fIdx); itDir != unitFileDir.end()) {
                                auto itInc = incDirs.find(itDir->second);
                                if (itInc != incDirs.end() && !itInc->second.empty()) {
                                    fPath = (std::filesystem::path(itInc->second) / fPath).lexically_normal().string();
                                }
                            }
                            auto itF = pathToFileId.find(fPath);
                            if (itF == pathToFileId.end()) {
                                globalFid = static_cast<unsigned int>(table.files.size() + 1);
                                pathToFileId.emplace(fPath, globalFid);
                                DbgFile df;
                                df.name = std::move(fPath);
                                df.id = globalFid;
                                table.files.emplace(globalFid, std::move(df));
                            } else {
                                globalFid = itF->second;
                            }
                            unitFileIdCache.emplace(fIdx, globalFid);
                        }

                        entries.push_back({
                            .line = lineNum,
                            .fileId = globalFid,
                            .addr = static_cast<uint16_t>(fullAddr),
                            .isEndSeq = isEnd
                        });
                    }
                }
            }
        }
    }

    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (e.line == 0) {
            continue;
        }
        unsigned int lineId = static_cast<unsigned int>(table.lines.size() + 1);
        DbgLine dl;
        dl.id = lineId;
        dl.fileId = e.fileId;
        dl.line = e.line;
        table.lines.emplace(lineId, std::move(dl));

        uint16_t endAddr = e.addr;
        if (!e.isEndSeq && i + 1 < entries.size()) {
            const auto& nextE = entries[i + 1];
            if (nextE.addr > e.addr && (nextE.addr - e.addr) < 1000) {
                endAddr = nextE.addr;
            }
        }
        if (endAddr <= e.addr) {
            endAddr = e.addr + 1;
        }
        for (uint32_t a = e.addr; a < endAddr && a <= 0xFFFF; ++a) {
            table.addrToLineId[static_cast<uint16_t>(a)] = lineId;
        }
    }

    size_t nmPos = 0;
    std::string_view nline;
    while (NextLine(nmOutput, nmPos, nline)) {
        std::string_view rem = nline;
        std::string_view nAddrStr = NextToken(rem);
        std::string_view symTypeTok = NextToken(rem);
        if (nAddrStr.empty() || symTypeTok.empty()) {
            continue;
        }
        const char symType = symTypeTok[0];
        std::string_view symName = symTypeTok.size() > 1 ? symTypeTok.substr(1) : NextToken(rem);
        if (!symName.empty() && symName[0] != '.' && symName[0] != '$') {
            uint64_t symAddr = 0;
            if (ParseHex64(nAddrStr, symAddr) && symAddr <= 0xFFFF) {
                unsigned int symId = static_cast<unsigned int>(table.syms.size() + 1);
                DbgSym sym;
                sym.name.assign(symName);
                sym.id = symId;
                sym.val = static_cast<int>(symAddr);

                auto u16Addr = static_cast<uint16_t>(symAddr);
                if (table.addrToSymId.find(u16Addr) == table.addrToSymId.end() || symType == 'T' || symType == 't') {
                    table.addrToSymId[u16Addr] = symId;
                }
                if (table.nameToSymId.find(sym.name) == table.nameToSymId.end() || symType == 'T' || symType == 't') {
                    table.nameToSymId[sym.name] = symId;
                }
                table.syms.emplace(symId, std::move(sym));
            }
        }
    }

    table.loaded = (!table.lines.empty() || !table.syms.empty());
    return table.loaded;
}

} // namespace Control
