#pragma once

#include "Hardware/Core/Cartridge.h"

namespace Control {

struct AppState;

void ApplyCartridgeConfig(AppState& state, const Core::Cartridge& cart);

}  // namespace Control
