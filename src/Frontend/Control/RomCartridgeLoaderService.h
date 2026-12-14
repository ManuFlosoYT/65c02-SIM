#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

struct EmulationState;
struct ROMState;
struct RenderState;

[[nodiscard]] std::expected<void, std::string> LoadBinaryRom(
    Backend::IEmulatorBackend& backend,
    ROMState& rom,
    const std::string& path,
    const std::vector<uint8_t>& data = {});

[[nodiscard]] std::expected<void, std::string> LoadCartridge(
    Backend::IEmulatorBackend& backend,
    ROMState& rom,
    EmulationState& emulation,
    RenderState& render,
    const std::string& path,
    const std::vector<uint8_t>& data = {});

}  // namespace Control
