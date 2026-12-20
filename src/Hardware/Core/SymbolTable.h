#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "Hardware/Core/SourceCodeCache.h"

namespace Control {

struct DbgFile {
    std::string name;
    unsigned int id = 0;
    unsigned int size = 0;
};

struct DbgMod {
    std::string name;
    unsigned int id = 0;
    unsigned int fileId = 0;
};

struct DbgType {
    unsigned int id = 0;
    std::string val;
};

struct DbgSym {
    std::string name;
    std::string addrsize;
    unsigned int id = 0;
    int typeId = -1;
    int scopeId = -1;
    int defLineId = -1;
    int val = -1;
    int segId = -1;
};

struct DbgSpan {
    unsigned int id = 0;
    unsigned int segId = 0;
    unsigned int start = 0;
    unsigned int size = 0;
};

struct DbgLine {
    unsigned int id = 0;
    unsigned int fileId = 0;
    unsigned int line = 0;
    std::vector<unsigned int> spanIds;
};

struct DbgScope {
    unsigned int id = 0;
    std::string name;
    std::string type;
    unsigned int size = 0;
    int parentId = -1;
};

struct DbgSeg {
    unsigned int id = 0;
    std::string name;
    unsigned int start = 0;
    unsigned int size = 0;
    std::string addrsize;
    std::string type;
};

class SymbolTable {
public:
    using ElfLoader = std::function<bool(SymbolTable& table, const std::string& elfPath)>;
    static void SetElfLoader(ElfLoader loader);

    SymbolTable() = default;
    ~SymbolTable() = default;
    SymbolTable(const SymbolTable& other);
    SymbolTable& operator=(const SymbolTable& other);
    SymbolTable(SymbolTable&& other) noexcept;
    SymbolTable& operator=(SymbolTable&& other) noexcept;

    void Clear();
    bool LoadFromFile(const std::string& path);
    bool LoadFromELF(const std::string& elfPath);
    bool LoadFromDebugInfo(const std::string& debugLineOutput, const std::string& nmOutput);

    void AddFile(DbgFile file);
    void AddSeg(DbgSeg seg);
    void AddSpan(DbgSpan span);
    void AddSym(DbgSym sym);
    void AddLine(DbgLine line);
    void IndexAddressSymbol(uint16_t address, unsigned int symId, bool overwrite = true);
    void IndexSymbolName(const std::string& name, unsigned int symId, bool overwrite = true);
    void IndexAddressLine(uint16_t address, unsigned int lineId);
    void RebuildIndicesFromParsed();
    void MarkLoaded(bool isLoaded);

    [[nodiscard]] const DbgSeg* GetSegment(unsigned int segId) const;
    [[nodiscard]] const DbgSpan* GetSpan(unsigned int spanId) const;
    [[nodiscard]] std::size_t GetFileCount() const { return files.size(); }
    [[nodiscard]] std::size_t GetLineCount() const { return lines.size(); }

    const DbgSym* GetSymbolAtAddress(uint16_t address) const;
    
    const DbgLine* GetLineForAddress(uint16_t address) const;

    const DbgFile* GetFile(unsigned int fileId) const;
    const DbgSym* FindSymbol(std::string_view name) const;
    const std::string& GetSourceLine(unsigned int fileId, unsigned int line) const;

    bool IsLoaded() const { return loaded; }
    std::size_t GetSymbolCount() const { return syms.size(); }
    std::size_t GetLabelCount() const { return addrToSymId.size(); }

private:
    struct StringHash {
        using is_transparent = void;
        [[nodiscard]] size_t operator()(std::string_view sv) const noexcept {
            return std::hash<std::string_view>{}(sv);
        }
    };

    static constexpr uint32_t kInvalidIndex = std::numeric_limits<uint32_t>::max();
    void BuildAddrSymTable() const;
    void BuildAddrLineTable() const;

    static ElfLoader s_elfLoader;
    bool loaded = false;

    std::unordered_map<unsigned int, DbgFile> files;
    std::unordered_map<unsigned int, DbgSym> syms;
    std::unordered_map<unsigned int, DbgSpan> spans;
    std::unordered_map<unsigned int, DbgLine> lines;
    std::unordered_map<unsigned int, DbgSeg> segs;
    mutable SourceCodeCache sourceCache;

    std::unordered_map<uint16_t, unsigned int> addrToSymId; 
    std::unordered_map<uint16_t, unsigned int> addrToLineId;
    std::unordered_map<std::string, unsigned int, StringHash, std::equal_to<>> nameToSymId;

    mutable std::mutex cacheMutex;
    mutable std::atomic<bool> addrSymReady{false};
    mutable std::atomic<bool> addrLineReady{false};
    mutable std::unique_ptr<std::array<uint32_t, 65536>> addrSymTable;
    mutable std::unique_ptr<std::array<uint32_t, 65536>> addrLineTable;
};

}  // namespace Control
