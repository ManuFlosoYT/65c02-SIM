#include "Frontend/Platform/PlatformAppRuntime.h"

#include <emscripten.h>
#include <string>
#include <utility>

#include "Frontend/Platform/PlatformUtils.h"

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
        if (ctx->callbacks.onAbortImGuiFrame) {
            ctx->callbacks.onAbortImGuiFrame();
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

void RunMainLoop(SDL_Window* /*window*/, MainLoopCallbacks callbacks) {
    static WasmLoopContext ctx;
    ctx.callbacks = std::move(callbacks);
    emscripten_set_main_loop_arg(WasmLoopTrampoline, &ctx, 0, 1);
}

}  // namespace Frontend::Platform
