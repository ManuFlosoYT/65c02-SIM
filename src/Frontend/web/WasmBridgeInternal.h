#pragma once

#include <cstdint>

namespace Control {
struct AppState;
}

namespace Frontend::Platform {
void DispatchWasmFilePicked(const char* filename, const uint8_t* data, int size);
}

namespace Frontend {
void SetWasmExportsAppState(Control::AppState* state) noexcept;
}
