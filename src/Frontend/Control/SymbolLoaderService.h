#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

struct ROMState;

class SymbolLoaderService {
public:
    static bool LoadFromFile(ROMState& rom, Backend::IEmulatorBackend* backend, const std::string& path);
    static bool LoadFromMemory(ROMState& rom,
                               Backend::IEmulatorBackend* backend,
                               std::string_view filename,
                               std::span<const uint8_t> bytes);
    static void SyncToBackend(ROMState& rom, Backend::IEmulatorBackend* backend);
};

}  // namespace Control
