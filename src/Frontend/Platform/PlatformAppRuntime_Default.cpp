#include "Frontend/Platform/PlatformAppRuntime.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <string>
#include <utility>

#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/Compiler/CompilerVFS.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/UpdateChecker.h"
#include "Frontend/Platform/PlatformHooks.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/SymbolTable.h"

namespace Frontend::Platform {

void ConfigureHeadlessServices() {
    Control::SymbolTable::SetElfLoader(&CompilerFrontend::LoadELF);
}

void ConfigurePlatformServices(Control::AppState& state, Control::SessionController& /*session*/) {
    ConfigureHeadlessServices();
    Control::SDKManager::CheckSDKStatus(state);
    Frontend::UpdateChecker::CheckForUpdates(PROJECT_VERSION, [&state](bool available, const std::string& version) {
        if (available) {
            state.update.latestVersionTag = version;
            state.update.available.store(true, std::memory_order_release);
        }
    });
}

void RunMainLoop(SDL_Window* window, MainLoopCallbacks callbacks) {
    int framesToRender = 2;

    auto runProtectedTick = [&]() {
        std::string crashError;
        const bool ok = RunProtected([&]() {
            if (callbacks.tickFrame) {
                callbacks.tickFrame();
            }
        }, crashError);
        if (!ok) {
            if (ImGui::GetCurrentContext() != nullptr) {
                ImGui::EndFrame();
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
                TrimProcessMemory();
                SDL_Event event;
                if (SDL_WaitEventTimeout(&event, 250)) {
                    ImGui_ImplSDL3_ProcessEvent(&event);
                    if (event.type == SDL_EVENT_QUIT ||
                        (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                         event.window.windowID == SDL_GetWindowID(window))) {
                        if (callbacks.onWindowCloseRequested) {
                            callbacks.onWindowCloseRequested();
                        }
                    }
                    framesToRender = 2;
                }
            }
            if (framesToRender > 0) {
                --framesToRender;
                runProtectedTick();
            }
        } else {
            framesToRender = 2;
            runProtectedTick();
        }
    }

    if (callbacks.onShutdown) {
        callbacks.onShutdown();
    }
}

void ShutdownPlatformServices() {
    Frontend::UpdateChecker::Cancel();
    CompilerVFS::Cleanup();
}

}  // namespace Frontend::Platform
