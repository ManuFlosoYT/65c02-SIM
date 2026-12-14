#pragma once

#include "Hardware/Core/Cartridge.h"

namespace Backend {
class IEmulatorBackend;
}

namespace Control {

struct EmulationState;
struct ROMState;
struct RenderState;

bool SaveDirtyCartridgeSDIfNeeded(Backend::IEmulatorBackend& backend);

void ApplyCartridgeConfig(Backend::IEmulatorBackend& backend,
                          ROMState& rom,
                          EmulationState& emulation,
                          RenderState& render,
                          const Core::Cartridge& cart);

}  // namespace Control
