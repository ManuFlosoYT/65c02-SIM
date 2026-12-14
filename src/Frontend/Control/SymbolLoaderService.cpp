#include "Frontend/Control/SymbolLoaderService.h"

#include <fstream>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace Control {

void SymbolLoaderService::SyncToBackend(ROMState& rom, Backend::IEmulatorBackend* backend) {
    if (backend != nullptr && rom.symbols.GetSymbolCount() > 0) {
        backend->GetSubroutineProfiler().SetSymbolTable(&rom.symbols);
    }
}

bool SymbolLoaderService::LoadFromFile(ROMState& rom, Backend::IEmulatorBackend* backend, const std::string& path) {
    if (!rom.symbols.LoadFromFile(path)) {
        return false;
    }
    SyncToBackend(rom, backend);
    return true;
}

bool SymbolLoaderService::LoadFromMemory(ROMState& rom,
                                         Backend::IEmulatorBackend* backend,
                                         std::string_view filename,
                                         std::span<const uint8_t> bytes) {
    if (bytes.empty()) {
        return false;
    }
    const auto tempPath = Frontend::Platform::GetTempFilePath(filename);
    std::ofstream ofs(tempPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return false;
    }
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    ofs.close();
    if (!ofs) {
        return false;
    }
    return LoadFromFile(rom, backend, tempPath.string());
}

}  // namespace Control
