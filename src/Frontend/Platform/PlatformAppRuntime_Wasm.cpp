#include "Frontend/Platform/PlatformAppRuntime.h"

#include <emscripten.h>
#include <imgui.h>
#include <string>
#include <utility>

#include "Frontend/Platform/PlatformUtils.h"
#include "Frontend/web/SharedUrlLoader.h"

namespace Frontend {
void SetWasmExportsAppState(Control::AppState* state) noexcept;
}  // namespace Frontend

namespace Frontend::Platform {

namespace {

struct WasmLoopContext {
    MainLoopCallbacks callbacks;
};

void WasmLoopTrampoline(void* arg) {
    auto* ctx = static_cast<WasmLoopContext*>(arg);
    std::string crashError;
    const bool ok = RunProtected([&]() {
        if (ctx->callbacks.tickFrame) {
            ctx->callbacks.tickFrame();
        }
    }, crashError);

    if (!ok) {
        if (ImGui::GetCurrentContext() != nullptr) {
            ImGui::EndFrame();
        }
        if (ctx->callbacks.onUnhandledException) {
            ctx->callbacks.onUnhandledException(crashError);
        }
    }

    if (ctx->callbacks.shouldExit && ctx->callbacks.shouldExit()) {
        emscripten_cancel_main_loop();
        if (ctx->callbacks.onShutdown) {
            ctx->callbacks.onShutdown();
        }
    }
}

}  // namespace

void ConfigureHeadlessServices() {}

void ConfigurePlatformServices(Control::AppState& state, Control::SessionController& session) {
    Frontend::SetWasmExportsAppState(&state);
    Frontend::SharedUrlLoader::Init(&state, &session);
}

void RunMainLoop(SDL_Window* /*window*/, MainLoopCallbacks callbacks) {
    static WasmLoopContext ctx;
    ctx.callbacks = std::move(callbacks);
    emscripten_set_main_loop_arg(WasmLoopTrampoline, &ctx, 0, 1);
}

void ShutdownPlatformServices() {
    Frontend::SetWasmExportsAppState(nullptr);
    Frontend::SharedUrlLoader::Reset();
}

}  // namespace Frontend::Platform
