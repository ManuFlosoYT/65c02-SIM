#pragma once

#include <functional>
#include <string_view>

struct SDL_Window;
union SDL_Event;

namespace Frontend::Platform {

struct MainLoopCallbacks {
    std::function<void()> tickFrame;
    std::function<bool()> isEmulationActive;
    std::function<bool()> shouldExit;
    std::function<void(const SDL_Event&)> onEvent;
    std::function<void()> onWindowCloseRequested;
    std::function<void()> onAbortImGuiFrame;
    std::function<void(std::string_view)> onUnhandledException;
    std::function<void()> onShutdown;
};

void RunMainLoop(SDL_Window* window, MainLoopCallbacks callbacks);

}  // namespace Frontend::Platform
