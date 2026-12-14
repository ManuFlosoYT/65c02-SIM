#include "Frontend/FrontendApplication.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/RecordingController.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/Control/SettingsController.h"
#include "Frontend/GL/GLLoader.h"
#include "Frontend/GUI/BackendErrorPopup.h"
#include "Frontend/GUI/ConsoleWindow.h"
#include "Frontend/GUI/ControlWindow.h"
#include "Frontend/GUI/Debugger/DebuggerHost.h"
#include "Frontend/GUI/IDEWindow.h"
#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Frontend/GUI/MIDI/MIDIWorkspaceWindow.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/SIDViewerWindow.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/GUI/UIModules.h"
#include "Frontend/GUI/Video/SIDWindowFrameGrabber.h"
#include "Frontend/GUI/Video/VRAMViewerWindow.h"
#include "Frontend/Platform/PlatformAppRuntime.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformHooks.h"
#include "Hardware/Core/Logger.h"
#include "IconPixels.h"

namespace Frontend {

FrontendApplication::FrontendApplication() = default;

FrontendApplication::~FrontendApplication() {
    if (!shutDown_) {
        Shutdown();
    }
}

bool FrontendApplication::TryInitializeSDL() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        Core::Logger::Error("Error: {}", SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);

    const auto windowFlags = static_cast<SDL_WindowFlags>(
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_MAXIMIZED);
    window_ = SDL_CreateWindow("65C02 Simulator " PROJECT_VERSION, 1920, 1080, windowFlags);
    if (window_ == nullptr) {
        Core::Logger::Error("Failed to create window: {}", SDL_GetError());
        return false;
    }

    SDL_Surface* icon = SDL_CreateSurfaceFrom(256, 256, SDL_PIXELFORMAT_RGBA32, (void*)icon_pixels_bin, 256 * 4);
    if (icon != nullptr) {
        SDL_SetWindowIcon(window_, icon);
        SDL_DestroySurface(icon);
    }

    glContext_ = SDL_GL_CreateContext(window_);
    if (glContext_ == nullptr) {
        Core::Logger::Error("Failed to create GL context: {}", SDL_GetError());
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        return false;
    }
    SDL_GL_MakeCurrent(window_, glContext_);
    SDL_GL_SetSwapInterval(1);

    if (!Frontend::GL::LoadFunctions()) {
        Core::Logger::Error("Failed to initialize OpenGL loader!");
        SDL_GL_DestroyContext(glContext_);
        glContext_ = nullptr;
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        return false;
    }

    return true;
}

bool FrontendApplication::InitializeSDL() {
    Platform::PreInitializeGraphics();
    if (TryInitializeSDL()) {
        return true;
    }
    return Platform::RetryInitializeGraphics([this]() { return TryInitializeSDL(); });
}

void FrontendApplication::InitializeImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& imguiIo = ImGui::GetIO();
    imguiIo.IniFilename = nullptr;

    float dpiScale = SDL_GetWindowDisplayScale(window_);
    if (dpiScale <= 0.0F) {
        dpiScale = 1.0F;
    }

    imguiIo.FontGlobalScale = 1.5F / dpiScale;

    ImGui::StyleColorsDark();
    SetupImGuiStyle();
    SetupModernStyle();
    SetupFont();

    styleBasis_ = std::make_unique<GUI::LayoutStyleBasis>();
    styleBasis_->compactStyle = ImGui::GetStyle();
    styleBasis_->compactFontScale = 1.5F;
    ImGui::GetStyle().ScaleAllSizes(1.0F / dpiScale);
    styleBasis_->desktopStyle = ImGui::GetStyle();
    styleBasis_->desktopFontScale = imguiIo.FontGlobalScale;

    ImGui_ImplSDL3_InitForOpenGL(window_, glContext_);
    ImGui_ImplOpenGL3_Init(Platform::DefaultGLSLVersion());
}

bool FrontendApplication::Initialize(const Args& args) {
    if (!InitializeSDL()) {
        return false;
    }

    state_ = std::make_unique<Control::AppState>();
    Control::ConfigManager::Init(*state_);
    state_->cachedSidSampleRate = kSidSampleRate;

    recording_ = std::make_unique<Control::RecordingController>();
    session_ = std::make_unique<Control::SessionController>(*state_, recording_.get());
    settings_ = std::make_unique<Control::SettingsController>(*state_, *session_);

    debuggerHost_ = std::make_unique<GUI::DebuggerHost>();
    controlPanel_ = std::make_unique<GUI::ControlPanel>();
    consolePanel_ = std::make_unique<GUI::ConsolePanel>();
    sidPanel_ = std::make_unique<GUI::SIDViewerPanel>();
    vramPanel_ = std::make_unique<GUI::VRAMViewerPanel>();
    idePanel_ = std::make_unique<GUI::IDEPanel>();
    midiPanel_ = std::make_unique<GUI::MIDIWorkspacePanel>();

    Platform::ConfigurePlatformServices(*state_, *session_);
    InitializeImGui();

    if (!args.romPath.empty()) {
        state_->rom.bin = args.romPath;
    }

    Platform::TrimProcessMemory();
    return true;
}

void FrontendApplication::HandleWindowCloseRequested() {
    if (session_->ShouldPromptCartridgeSDSave()) {
        if (state_->backend) {
            state_->backend->Pause();
        }
        state_->popups.showCartridgeSavePrompt = true;
        state_->popups.pendingCartridgeAction = Control::PendingCartridgeAction::Exit;
    } else {
        done_ = true;
    }
}

void FrontendApplication::HandleSDLEvents() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        ImGui_ImplSDL3_ProcessEvent(&event);
        if (event.type == SDL_EVENT_QUIT ||
            (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
             event.window.windowID == SDL_GetWindowID(window_))) {
            HandleWindowCloseRequested();
        }
    }
}

bool FrontendApplication::IsEmulationActive() const noexcept {
    return (state_->backend && !state_->backend->IsPaused() && !state_->backend->IsHalted()) ||
           state_->emulation.isRecordingVideo ||
           (state_->ide.open && state_->ide.mode == Control::IDEMode::MIDI && midiPanel_->IsAudioActive());
}

void FrontendApplication::TickFrame() {
    if (Control::ConfigManager::CheckAutoReload(*state_)) {
        settings_->ApplyToBackend();
        settings_->CaptureSavedSnapshot();
    }

    HandleSDLEvents();

    if (state_->requestExit) {
        done_ = true;
    }

    if (state_->backend && state_->backend->HasError()) {
        session_->TriggerBackendError(state_->backend->GetLastError(), true);
        state_->backend->ClearError();
    }

    if (state_->backend && !state_->backend->IsPaused()) {
        state_->emulation.instructionsPerFrame = state_->backend->GetTargetIPS();
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const auto& layout = GUI::ResolveLayoutStrategy(state_->render.layoutOverride, viewport->WorkSize);
    const GUI::LayoutMetrics metrics =
        layout.ApplyViewportAndStyle(*viewport, *styleBasis_, ImGui::GetIO(), ImGui::GetStyle());
    state_->render.uiScale = metrics.uiScale;
    state_->render.crtTime = static_cast<float>(SDL_GetTicks()) / 1000.0F;

    const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;

    Platform::PollPendingDialogs();

    const bool shouldEmitCycles = state_->HasBackend() && !state_->backend->IsPaused() &&
                                  !state_->backend->IsHalted() && !state_->lastBackendError.active;
    state_->popups.UpdateWatchdog(shouldEmitCycles,
                                  state_->backend ? state_->backend->GetTotalCycles() : 0ULL,
                                  SDL_GetTicks());

    GUI::PopupManager::Draw(*state_, *session_);
    GUI::DrawBackendErrorPopup(*state_, *session_);

    GUI::WorkspacePanels panels{
        .session = *session_,
        .settings = *settings_,
        .recording = *recording_,
        .debuggerHost = *debuggerHost_,
        .controlPanel = *controlPanel_,
        .consolePanel = *consolePanel_,
        .sidPanel = *sidPanel_,
        .vramPanel = *vramPanel_,
        .idePanel = *idePanel_,
        .midiPanel = *midiPanel_,
    };
    Frontend::DrawGUIWindows(*state_, panels, layout, metrics, windowFlags);

    ImGui::Render();
    const ImGuiIO& imguiIo = ImGui::GetIO();
    glViewport(0, 0, static_cast<int>(imguiIo.DisplaySize.x), static_cast<int>(imguiIo.DisplaySize.y));
    glClearColor(0.0F, 0.0F, 0.0F, 1.00F);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    recording_->Update(*state_, [this]() { GUI::SIDWindowFrameGrabber::CaptureSIDWindow(*state_); });

    SDL_GL_SwapWindow(window_);

    session_->EnsureBackendStartedWithInitialRom();
}

void FrontendApplication::Shutdown() {
    if (shutDown_) {
        return;
    }
    shutDown_ = true;

    if (recording_ && state_) {
        recording_->StopAndDetach(*state_);
    }
    if (state_) {
        Control::ConfigManager::Save(*state_);
    }
    if (session_) {
        session_->DestroyBackend();
    }
    Platform::ClearPendingCallbacks();

    // Release GL resources owned by panels and state while the GL context is still active.
    debuggerHost_.reset();
    vramPanel_.reset();
    if (state_) {
        state_->render.Destroy();
    }

    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    if (glContext_ != nullptr) {
        SDL_GL_DestroyContext(glContext_);
        glContext_ = nullptr;
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();

    Platform::ShutdownPlatformServices();
}

int FrontendApplication::Run(const Args& args) {
    if (!Initialize(args)) {
        return -1;
    }

    Platform::MainLoopCallbacks callbacks{
        .tickFrame = [this]() { TickFrame(); },
        .isEmulationActive = [this]() { return IsEmulationActive(); },
        .shouldExit = [this]() { return done_; },
        .onWindowCloseRequested = [this]() { HandleWindowCloseRequested(); },
        .onUnhandledException =
            [this](std::string_view err) {
                if (session_) {
                    session_->DestroyBackend();
                    session_->TriggerBackendError(err, true);
                }
            },
        .onShutdown = [this]() { Shutdown(); },
    };

    Platform::RunMainLoop(window_, std::move(callbacks));
    return 0;
}

}  // namespace Frontend
