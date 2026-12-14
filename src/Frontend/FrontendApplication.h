#pragma once

#include <memory>

#include "Frontend/CliArgsParser.h"

struct SDL_Window;
using SDL_GLContext = struct SDL_GLContextState*;

namespace Control {
struct AppState;
class RecordingController;
class SessionController;
class SettingsController;
}  // namespace Control

namespace GUI {
class ConsolePanel;
class ControlPanel;
class DebuggerHost;
class IDEPanel;
class MIDIWorkspacePanel;
class SIDViewerPanel;
class VRAMViewerPanel;
struct LayoutStyleBasis;
}  // namespace GUI

namespace Frontend {

class FrontendApplication {
public:
    FrontendApplication();
    ~FrontendApplication();

    FrontendApplication(const FrontendApplication&) = delete;
    FrontendApplication& operator=(const FrontendApplication&) = delete;
    FrontendApplication(FrontendApplication&&) = delete;
    FrontendApplication& operator=(FrontendApplication&&) = delete;

    [[nodiscard]] int Run(const Args& args);

private:
    bool Initialize(const Args& args);
    bool InitializeSDL();
    bool TryInitializeSDL();
    void InitializeImGui();
    void HandleSDLEvents();
    void HandleWindowCloseRequested();
    void TickFrame();
    [[nodiscard]] bool IsEmulationActive() const noexcept;
    void Shutdown();

    static constexpr int kSidSampleRate = 48000;

    SDL_Window* window_ = nullptr;
    SDL_GLContext glContext_ = nullptr;
    bool done_ = false;
    bool shutDown_ = false;

    std::unique_ptr<GUI::LayoutStyleBasis> styleBasis_;
    std::unique_ptr<Control::AppState> state_;
    std::unique_ptr<Control::RecordingController> recording_;
    std::unique_ptr<Control::SessionController> session_;
    std::unique_ptr<Control::SettingsController> settings_;

    std::unique_ptr<GUI::DebuggerHost> debuggerHost_;
    std::unique_ptr<GUI::ControlPanel> controlPanel_;
    std::unique_ptr<GUI::ConsolePanel> consolePanel_;
    std::unique_ptr<GUI::SIDViewerPanel> sidPanel_;
    std::unique_ptr<GUI::VRAMViewerPanel> vramPanel_;
    std::unique_ptr<GUI::IDEPanel> idePanel_;
    std::unique_ptr<GUI::MIDIWorkspacePanel> midiPanel_;
};

}  // namespace Frontend
