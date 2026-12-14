#pragma once

#include <functional>
#include <string_view>

struct SDL_Window;

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace Frontend::Platform {

struct MainLoopCallbacks {
    std::function<void()> tickFrame;
    std::function<bool()> isEmulationActive;
    std::function<bool()> shouldExit;
    std::function<void()> onWindowCloseRequested;
    std::function<void(std::string_view)> onUnhandledException;
    std::function<void()> onShutdown;
};

void ConfigureHeadlessServices();
void ConfigurePlatformServices(Control::AppState& state, Control::SessionController& session);
void RunMainLoop(SDL_Window* window, MainLoopCallbacks callbacks);
void ShutdownPlatformServices();

}  // namespace Frontend::Platform
