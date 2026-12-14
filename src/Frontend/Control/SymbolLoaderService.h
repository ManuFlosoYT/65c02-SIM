#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Control {

struct AppState;

class SymbolLoaderService {
public:
    static bool LoadFromFile(AppState& state, const std::string& path);
    static bool LoadFromMemory(AppState& state, std::string_view filename, std::span<const uint8_t> bytes);
    static void SyncToBackend(AppState& state);
};

}  // namespace Control
