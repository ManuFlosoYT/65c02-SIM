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
      symIdToIndex(other.symIdToIndex),
      lineIdToIndex(other.lineIdToIndex),
      sourceCache(other.sourceCache),
      nameToSymIndex(other.nameToSymIndex),
      labelCount(other.labelCount) {
    std::lock_guard<std::mutex> lock(other.cacheMutex);
    if (other.addrSymTable) {
        addrSymTable = std::make_unique<std::array<uint32_t, 65536>>(*other.addrSymTable);
    }
    if (other.addrLineTable) {
        addrLineTable = std::make_unique<std::array<uint32_t, 65536>>(*other.addrLineTable);
    }
    addrSymReady.store(other.addrSymReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    addrLineReady.store(other.addrLineReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
}

SymbolTable& SymbolTable::operator=(const SymbolTable& other) {
    if (this == &other) {
        return *this;
    }
    std::scoped_lock lock(cacheMutex, other.cacheMutex);
    loaded = other.loaded;
    files = other.files;
    syms = other.syms;
    spans = other.spans;
    lines = other.lines;
    segs = other.segs;
    symIdToIndex = other.symIdToIndex;
    lineIdToIndex = other.lineIdToIndex;
    sourceCache = other.sourceCache;
    nameToSymIndex = other.nameToSymIndex;
    labelCount = other.labelCount;
    if (other.addrSymTable) {
        addrSymTable = std::make_unique<std::array<uint32_t, 65536>>(*other.addrSymTable);
    } else {
        addrSymTable.reset();
    }
    if (other.addrLineTable) {
        addrLineTable = std::make_unique<std::array<uint32_t, 65536>>(*other.addrLineTable);
    } else {
        addrLineTable.reset();
    }
    addrSymReady.store(other.addrSymReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    addrLineReady.store(other.addrLineReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    return *this;
}

SymbolTable::SymbolTable(SymbolTable&& other) noexcept
    : loaded(other.loaded),
      files(std::move(other.files)),
      syms(std::move(other.syms)),
      spans(std::move(other.spans)),
      lines(std::move(other.lines)),
      segs(std::move(other.segs)),
      symIdToIndex(std::move(other.symIdToIndex)),
      lineIdToIndex(std::move(other.lineIdToIndex)),
      sourceCache(std::move(other.sourceCache)),
      nameToSymIndex(std::move(other.nameToSymIndex)),
      labelCount(other.labelCount),
      addrSymReady(other.addrSymReady.load(std::memory_order_relaxed)),
      addrLineReady(other.addrLineReady.load(std::memory_order_relaxed)),
      addrSymTable(std::move(other.addrSymTable)),
      addrLineTable(std::move(other.addrLineTable)) {
    other.loaded = false;
    other.labelCount = 0;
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
    symIdToIndex = std::move(other.symIdToIndex);
    lineIdToIndex = std::move(other.lineIdToIndex);
    sourceCache = std::move(other.sourceCache);
    nameToSymIndex = std::move(other.nameToSymIndex);
    labelCount = other.labelCount;
    addrSymTable = std::move(other.addrSymTable);
    addrLineTable = std::move(other.addrLineTable);
    addrSymReady.store(other.addrSymReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    addrLineReady.store(other.addrLineReady.load(std::memory_order_relaxed), std::memory_order_relaxed);
    other.loaded = false;
    other.labelCount = 0;
    other.addrSymReady.store(false, std::memory_order_relaxed);
    other.addrLineReady.store(false, std::memory_order_relaxed);
    return *this;
}

void SymbolTable::SetElfLoader(ElfLoader loader) {
    s_elfLoader = std::move(loader);
}

void SymbolTable::Clear() {
    std::lock_guard<std::mutex> lock(cacheMutex);
    files.clear();
    syms.clear();
    spans.clear();
    lines.clear();
    segs.clear();
    symIdToIndex.clear();
    lineIdToIndex.clear();
    sourceCache.Clear();
    nameToSymIndex.clear();
    labelCount = 0;
    addrSymReady.store(false, std::memory_order_release);
    addrLineReady.store(false, std::memory_order_release);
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
    auto [it, inserted] = symIdToIndex.try_emplace(id, static_cast<uint32_t>(syms.size()));
    if (inserted) {
        syms.push_back(std::move(sym));
    } else {
        syms[it->second] = std::move(sym);
    }
}

void SymbolTable::AddLine(DbgLine line) {
    const unsigned int id = line.id;
    auto [it, inserted] = lineIdToIndex.try_emplace(id, static_cast<uint32_t>(lines.size()));
    if (inserted) {
        lines.push_back(std::move(line));
    } else {
        lines[it->second] = std::move(line);
    }
}

void SymbolTable::IndexAddressSymbol(uint16_t address, unsigned int symId, bool overwrite) {
    auto symIt = symIdToIndex.find(symId);
    if (symIt == symIdToIndex.end()) {
        return;
    }
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (!addrSymTable) {
        addrSymTable = std::make_unique<std::array<uint32_t, 65536>>();
        addrSymTable->fill(kInvalidIndex);
    }
    uint32_t& slot = (*addrSymTable)[address];
    if (slot == kInvalidIndex) {
        slot = symIt->second;
        labelCount++;
        addrSymReady.store(true, std::memory_order_release);
    } else if (overwrite) {
        slot = symIt->second;
        addrSymReady.store(true, std::memory_order_release);
    }
}

void SymbolTable::IndexSymbolName(const std::string& name, unsigned int symId, bool overwrite) {
    auto symIt = symIdToIndex.find(symId);
    if (symIt == symIdToIndex.end()) {
        return;
    }
    if (overwrite) {
        nameToSymIndex[name] = symIt->second;
    } else {
        nameToSymIndex.try_emplace(name, symIt->second);
    }
}

void SymbolTable::IndexAddressLine(uint16_t address, unsigned int lineId) {
    auto lineIt = lineIdToIndex.find(lineId);
    if (lineIt == lineIdToIndex.end()) {
        return;
    }
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (!addrLineTable) {
        addrLineTable = std::make_unique<std::array<uint32_t, 65536>>();
        addrLineTable->fill(kInvalidIndex);
    }
    (*addrLineTable)[address] = lineIt->second;
    addrLineReady.store(true, std::memory_order_release);
}

void SymbolTable::RebuildIndicesFromParsed() {
    std::lock_guard<std::mutex> lock(cacheMutex);
    nameToSymIndex.clear();
    nameToSymIndex.reserve(syms.size());
    if (!addrSymTable) {
        addrSymTable = std::make_unique<std::array<uint32_t, 65536>>();
    }
    addrSymTable->fill(kInvalidIndex);
    labelCount = 0;

    for (uint32_t idx = 0; idx < syms.size(); ++idx) {
        const auto& sym = syms[idx];
        if (sym.val >= 0 && !sym.name.empty() && sym.name[0] != '@') {
            auto& slot = (*addrSymTable)[static_cast<uint16_t>(sym.val)];
            if (slot == kInvalidIndex) {
                labelCount++;
            }
            slot = idx;
        }
        if (!sym.name.empty()) {
            nameToSymIndex[sym.name] = idx;
        }
    }

    if (!addrLineTable) {
        addrLineTable = std::make_unique<std::array<uint32_t, 65536>>();
    }
    addrLineTable->fill(kInvalidIndex);
    for (uint32_t idx = 0; idx < lines.size(); ++idx) {
        auto& dbgLine = lines[idx];
        for (unsigned int spanId : dbgLine.spanIds) {
            auto itSpan = spans.find(spanId);
            if (itSpan != spans.end()) {
                auto itSeg = segs.find(itSpan->second.segId);
                if (itSeg != segs.end()) {
                    const auto absAddr = static_cast<uint16_t>(itSeg->second.start + itSpan->second.start);
                    (*addrLineTable)[absAddr] = idx;
                }
            }
        }
        std::vector<unsigned int>().swap(dbgLine.spanIds);
    }

    // Release temporary parse maps once dense lookup tables are built
    decltype(spans)().swap(spans);
    decltype(segs)().swap(segs);
    decltype(symIdToIndex)().swap(symIdToIndex);
    decltype(lineIdToIndex)().swap(lineIdToIndex);

    addrSymReady.store(labelCount > 0, std::memory_order_release);
    addrLineReady.store(!lines.empty(), std::memory_order_release);
}

void SymbolTable::MarkLoaded(bool isLoaded) {
    loaded = isLoaded;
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

const DbgSym* SymbolTable::GetSymbolAtAddress(uint16_t address) const {
    if (!addrSymReady.load(std::memory_order_acquire) || !addrSymTable) {
        return nullptr;
    }
    const uint32_t idx = (*addrSymTable)[address];
    return idx != kInvalidIndex && idx < syms.size() ? &syms[idx] : nullptr;
}

const DbgLine* SymbolTable::GetLineForAddress(uint16_t address) const {
    if (!addrLineReady.load(std::memory_order_acquire) || !addrLineTable) {
        return nullptr;
    }
    const uint32_t idx = (*addrLineTable)[address];
    return idx != kInvalidIndex && idx < lines.size() ? &lines[idx] : nullptr;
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
        auto it = nameToSymIndex.find(key);
        if (it != nameToSymIndex.end() && it->second < syms.size()) {
            return &syms[it->second];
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
