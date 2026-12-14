#include <cstdint>
#include <emscripten.h>

#include "Frontend/Control/AppState.h"
#include "Frontend/web/SharedUrlLoader.h"

namespace Frontend::Platform {
void DispatchWasmFilePicked(const char* filename, const uint8_t* data, int size);
}  // namespace Frontend::Platform

namespace Frontend {

namespace {
Control::AppState* g_wasmExportsAppState = nullptr;
}  // namespace

void SetWasmExportsAppState(Control::AppState* state) noexcept {
    g_wasmExportsAppState = state;
}

}  // namespace Frontend

extern "C" {

EMSCRIPTEN_KEEPALIVE
void Wasm_OnFilePicked(const char* filename, const uint8_t* data, int size) {
    Frontend::Platform::DispatchWasmFilePicked(filename, data, size);
}

EMSCRIPTEN_KEEPALIVE
void Wasm_LoadSharedData(const uint8_t* data, int size) {
    Frontend::SharedUrlLoader::LoadPayload(data, static_cast<size_t>(size));
}

EMSCRIPTEN_KEEPALIVE
void Wasm_CheckURLHash() {
    Frontend::SharedUrlLoader::CheckUrlParameters();
}

EMSCRIPTEN_KEEPALIVE
void Wasm_InjectText(const char* text) {
    auto* state = Frontend::g_wasmExportsAppState;
    if (state != nullptr && state->backend && text != nullptr && text[0] != '\0') {
        state->backend->InjectText(text);
    }
}

EMSCRIPTEN_KEEPALIVE
void Wasm_InjectKey(int keyCode) {
    auto* state = Frontend::g_wasmExportsAppState;
    if (state != nullptr && state->backend) {
        state->backend->InjectKey(static_cast<char>(keyCode));
    }
}

EMSCRIPTEN_KEEPALIVE
void Wasm_SetLayoutMode(int mode) {
    auto* state = Frontend::g_wasmExportsAppState;
    if (state != nullptr) {
        state->render.layoutOverride = (mode == 0) ? Control::LayoutModeOverride::ForceDesktop
                                     : (mode == 1) ? Control::LayoutModeOverride::ForceTabbed
                                                   : Control::LayoutModeOverride::Auto;
    }
}

}  // extern "C"
