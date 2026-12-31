#include "Frontend/Control/SymbolLoaderService.h"

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/FileUtils.h"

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
    if (!Hardware::FileUtils::WriteBinaryFile(tempPath, bytes)) {
        return false;
    }
    return LoadFromFile(rom, backend, tempPath.string());
}

}  // namespace Control
