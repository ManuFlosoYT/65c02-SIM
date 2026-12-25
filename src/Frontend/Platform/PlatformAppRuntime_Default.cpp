#include "Frontend/Platform/PlatformAppRuntime.h"

#include <SDL3/SDL.h>
#include <string>
#include <utility>

#include "Frontend/Platform/PlatformHooks.h"
#include "Frontend/Platform/PlatformUtils.h"

namespace Frontend::Platform {

void RunMainLoop(SDL_Window* window, MainLoopCallbacks callbacks) {
    int framesToRender = 2;
    bool trimmedForIdle = false;

    auto runProtectedTick = [&]() {
        std::string crashError;
        const bool ok = RunProtected([&]() {
            if (callbacks.tickFrame) {
                callbacks.tickFrame();
            }
        }, crashError);
        if (!ok) {
            if (callbacks.onAbortImGuiFrame) {
                callbacks.onAbortImGuiFrame();
            }
            if (callbacks.onUnhandledException) {
                callbacks.onUnhandledException(crashError);
            }
        }
    };

    while (callbacks.shouldExit && !callbacks.shouldExit()) {
        const bool active = callbacks.isEmulationActive && callbacks.isEmulationActive();
        if (!active) {
            if (framesToRender <= 0) {
                if (!trimmedForIdle) {
                    TrimProcessMemory();
                    trimmedForIdle = true;
                }
                SDL_Event event;
                if (SDL_WaitEventTimeout(&event, 250)) {
                    if (callbacks.onEvent) {
                        callbacks.onEvent(event);
                    }
                    if (event.type == SDL_EVENT_QUIT ||
                        (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                         event.window.windowID == SDL_GetWindowID(window))) {
                        if (callbacks.onWindowCloseRequested) {
                            callbacks.onWindowCloseRequested();
                        }
                    }
                    framesToRender = 2;
                    trimmedForIdle = false;
                }
            }
            if (framesToRender > 0) {
                --framesToRender;
                runProtectedTick();
            }
        } else {
            framesToRender = 2;
            trimmedForIdle = false;
            runProtectedTick();
        }
    }

    if (callbacks.onShutdown) {
        callbacks.onShutdown();
    }
}

}  // namespace Frontend::Platform
