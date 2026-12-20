#include "Hardware/Core/SymbolTable.h"
#include "Hardware/Core/DbgFormatParser.h"
#include "Hardware/Core/DwarfNmParser.h"

#include <cstring>

namespace Control {

SymbolTable::ElfLoader SymbolTable::s_elfLoader = nullptr;

SymbolTable::SymbolTable(const SymbolTable& other)
    : loaded(other.loaded),
      files(other.files),
      syms(other.syms),
      spans(other.spans),
      lines(other.lines),
      segs(other.segs),
      sourceCache(other.sourceCache),
      addrToSymId(other.addrToSymId),
      addrToLineId(other.addrToLineId),
      nameToSymId(other.nameToSymId) {}

SymbolTable& SymbolTable::operator=(const SymbolTable& other) {
    if (this == &other) {
        return *this;
    }
    loaded = other.loaded;
    files = other.files;
    syms = other.syms;
    spans = other.spans;
    lines = other.lines;
    segs = other.segs;
    sourceCache = other.sourceCache;
    addrToSymId = other.addrToSymId;
    addrToLineId = other.addrToLineId;
    nameToSymId = other.nameToSymId;
    addrSymReady.store(false, std::memory_order_relaxed);
    addrLineReady.store(false, std::memory_order_relaxed);
    addrSymTable.reset();
    addrLineTable.reset();
    return *this;
}

SymbolTable::SymbolTable(SymbolTable&& other) noexcept
    : loaded(other.loaded),
      files(std::move(other.files)),
      syms(std::move(other.syms)),
      spans(std::move(other.spans)),
      lines(std::move(other.lines)),
      segs(std::move(other.segs)),
      sourceCache(std::move(other.sourceCache)),
      addrToSymId(std::move(other.addrToSymId)),
      addrToLineId(std::move(other.addrToLineId)),
      nameToSymId(std::move(other.nameToSymId)),
      addrSymReady(other.addrSymReady.load(std::memory_order_relaxed)),
      addrLineReady(other.addrLineReady.load(std::memory_order_relaxed)),
      addrSymTable(std::move(other.addrSymTable)),
      addrLineTable(std::move(other.addrLineTable)) {
    other.loaded = false;
    other.addrSymReady.store(false, std::memory_order_relaxed);
    other.addrLineReady.store(false, std::memory_order_relaxed);
}

SymbolTable& SymbolTable::operator=(SymbolTable&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    loaded = other.loaded;
    files = std::move(other.files);
    syms = std::move(other.syms);
    spans = std::move(other.spans);
    lines = std::move(other.lines);
    segs = std::move(other.segs);
    sourceCache = std::move(other.sourceCache);
    addrToSymId = std::move(other.addrToSymId);
    addrToLineId = std::move(other.addrToLineId);
    nameToSymId = std::move(other.nameToSymId);
    addrSymTable = std::move(other.addrSymTable);
    addrLineTable = std::move(other.addrLineTable);
    addrSymReady.store(other.addrSymReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    addrLineReady.store(other.addrLineReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    other.loaded = false;
    other.addrSymReady.store(false, std::memory_order_relaxed);
    other.addrLineReady.store(false, std::memory_order_relaxed);
    return *this;
}

void SymbolTable::SetElfLoader(ElfLoader loader) {
    s_elfLoader = std::move(loader);
}

void SymbolTable::Clear() {
    files.clear();
    syms.clear();
    spans.clear();
    lines.clear();
    segs.clear();
    sourceCache.Clear();
    addrToSymId.clear();
    addrToLineId.clear();
    nameToSymId.clear();
    addrSymReady.store(false, std::memory_order_relaxed);
    addrLineReady.store(false, std::memory_order_relaxed);
    addrSymTable.reset();
    addrLineTable.reset();
    loaded = false;
}

void SymbolTable::AddFile(DbgFile file) {
    const unsigned int id = file.id;
    files.insert_or_assign(id, std::move(file));
}

void SymbolTable::AddSeg(DbgSeg seg) {
    const unsigned int id = seg.id;
    segs.insert_or_assign(id, std::move(seg));
}

void SymbolTable::AddSpan(DbgSpan span) {
    spans.insert_or_assign(span.id, span);
}

void SymbolTable::AddSym(DbgSym sym) {
    const unsigned int id = sym.id;
    syms.insert_or_assign(id, std::move(sym));
}

void SymbolTable::AddLine(DbgLine line) {
    const unsigned int id = line.id;
    lines.insert_or_assign(id, std::move(line));
}

void SymbolTable::IndexAddressSymbol(uint16_t address, unsigned int symId, bool overwrite) {
    if (overwrite) {
        addrToSymId[address] = symId;
    } else {
        addrToSymId.try_emplace(address, symId);
    }
    addrSymReady.store(false, std::memory_order_relaxed);
}

void SymbolTable::IndexSymbolName(const std::string& name, unsigned int symId, bool overwrite) {
    if (overwrite) {
        nameToSymId[name] = symId;
    } else {
        nameToSymId.try_emplace(name, symId);
    }
}

void SymbolTable::IndexAddressLine(uint16_t address, unsigned int lineId) {
    addrToLineId[address] = lineId;
    addrLineReady.store(false, std::memory_order_relaxed);
}

void SymbolTable::RebuildIndicesFromParsed() {
    addrToSymId.reserve(syms.size());
    nameToSymId.reserve(syms.size());
    for (const auto& [symId, sym] : syms) {
        if (sym.val >= 0 && !sym.name.empty() && sym.name[0] != '@') {
            addrToSymId[static_cast<uint16_t>(sym.val)] = symId;
        }
        if (!sym.name.empty()) {
            nameToSymId[sym.name] = symId;
        }
    }

    for (const auto& [lineId, dbgLine] : lines) {
        for (unsigned int spanId : dbgLine.spanIds) {
            auto itSpan = spans.find(spanId);
            if (itSpan != spans.end()) {
                auto itSeg = segs.find(itSpan->second.segId);
                if (itSeg != segs.end()) {
                    const auto absAddr = static_cast<uint16_t>(itSeg->second.start + itSpan->second.start);
                    addrToLineId[absAddr] = lineId;
                }
            }
        }
    }

    addrSymReady.store(false, std::memory_order_relaxed);
    addrLineReady.store(false, std::memory_order_relaxed);
}

void SymbolTable::MarkLoaded(bool isLoaded) {
    loaded = isLoaded;
    addrSymReady.store(false, std::memory_order_relaxed);
    addrLineReady.store(false, std::memory_order_relaxed);
}

const DbgSeg* SymbolTable::GetSegment(unsigned int segId) const {
    auto iter = segs.find(segId);
    return iter != segs.end() ? &iter->second : nullptr;
}

const DbgSpan* SymbolTable::GetSpan(unsigned int spanId) const {
    auto iter = spans.find(spanId);
    return iter != spans.end() ? &iter->second : nullptr;
}

bool SymbolTable::LoadFromFile(const std::string& path) {
    if (path.ends_with(".elf")) {
        return LoadFromELF(path);
    }
    Clear();
    return DbgFormatParser::ParseFile(path, *this);
}

void SymbolTable::BuildAddrSymTable() const {
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (addrSymReady.load(std::memory_order_relaxed)) {
        return;
    }
    if (!addrSymTable) {
        addrSymTable = std::make_unique<std::array<uint32_t, 65536>>();
    }
    addrSymTable->fill(kInvalidIndex);
    for (const auto& [addr, symId] : addrToSymId) {
        (*addrSymTable)[addr] = symId;
    }
    addrSymReady.store(true, std::memory_order_release);
}

void SymbolTable::BuildAddrLineTable() const {
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (addrLineReady.load(std::memory_order_relaxed)) {
        return;
    }
    if (!addrLineTable) {
        addrLineTable = std::make_unique<std::array<uint32_t, 65536>>();
    }
    addrLineTable->fill(kInvalidIndex);
    for (const auto& [addr, lineId] : addrToLineId) {
        (*addrLineTable)[addr] = lineId;
    }
    addrLineReady.store(true, std::memory_order_release);
}

const DbgSym* SymbolTable::GetSymbolAtAddress(uint16_t address) const {
    if (addrToSymId.empty()) {
        return nullptr;
    }
    if (!addrSymReady.load(std::memory_order_acquire)) {
        BuildAddrSymTable();
    }
    const uint32_t symId = (*addrSymTable)[address];
    if (symId == kInvalidIndex) {
        return nullptr;
    }
    auto symIt = syms.find(symId);
    return symIt != syms.end() ? &symIt->second : nullptr;
}

const DbgLine* SymbolTable::GetLineForAddress(uint16_t address) const {
    if (addrToLineId.empty()) {
        return nullptr;
    }
    if (!addrLineReady.load(std::memory_order_acquire)) {
        BuildAddrLineTable();
    }
    const uint32_t lineId = (*addrLineTable)[address];
    if (lineId == kInvalidIndex) {
        return nullptr;
    }
    auto valIt = lines.find(lineId);
    return valIt != lines.end() ? &valIt->second : nullptr;
}

const DbgFile* SymbolTable::GetFile(unsigned int fileId) const {
    auto iter = files.find(fileId);
    return iter != files.end() ? &iter->second : nullptr;
}

const DbgSym* SymbolTable::FindSymbol(std::string_view name) const {
    if (name.empty()) {
        return nullptr;
    }

    auto lookup = [this](std::string_view key) -> const DbgSym* {
        auto it = nameToSymId.find(key);
        if (it != nameToSymId.end()) {
            auto symIt = syms.find(it->second);
            if (symIt != syms.end()) {
                return &symIt->second;
            }
        }
        return nullptr;
    };

    if (const auto* sym = lookup(name)) {
        return sym;
    }
    if (name.size() < 255) {
        std::array<char, 256> prefixed{};
        prefixed[0] = '_';
        std::memcpy(prefixed.data() + 1, name.data(), name.size());
        if (const auto* sym = lookup(std::string_view(prefixed.data(), name.size() + 1))) {
            return sym;
        }
    } else {
        std::string prefixed;
        prefixed.reserve(name.size() + 1);
        prefixed.push_back('_');
        prefixed.append(name);
        if (const auto* sym = lookup(prefixed)) {
            return sym;
        }
    }
    if (name.front() == '_') {
        if (const auto* sym = lookup(name.substr(1))) {
            return sym;
        }
    }

    return nullptr;
}

bool SymbolTable::LoadFromELF(const std::string& elfPath) {
    if (s_elfLoader) {
        return s_elfLoader(*this, elfPath);
    }
    return false;
}

bool SymbolTable::LoadFromDebugInfo(const std::string& debugLineOutput, const std::string& nmOutput) {
    Clear();
    return DwarfNmParser::Parse(debugLineOutput, nmOutput, *this);
}

const std::string& SymbolTable::GetSourceLine(unsigned int fileId, unsigned int line) const {
    return sourceCache.GetSourceLine(*this, fileId, line);
}

}  // namespace Control
