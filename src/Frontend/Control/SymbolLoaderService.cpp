#include "Frontend/Control/SymbolLoaderService.h"

#include <fstream>
#include <string>

#include "Frontend/Control/AppState.h"

namespace Control {

void SymbolLoaderService::SyncToBackend(AppState& state) {
    if (state.backend && state.rom.symbols.GetSymbolCount() > 0) {
        state.backend->GetSubroutineProfiler().SetSymbolTable(&state.rom.symbols);
    }
}

bool SymbolLoaderService::LoadFromFile(AppState& state, const std::string& path) {
    if (!state.rom.symbols.LoadFromFile(path)) {
        return false;
    }
    SyncToBackend(state);
    return true;
}

bool SymbolLoaderService::LoadFromMemory(AppState& state, std::string_view filename, std::span<const uint8_t> bytes) {
    if (bytes.empty()) {
        return false;
    }
    const std::string tempPath = "/tmp/" + std::string(filename);
    std::ofstream ofs(tempPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    ofs.close();
    if (!ofs) {
        return false;
    }
    return LoadFromFile(state, tempPath);
}

}  // namespace Control
