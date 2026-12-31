#include "Frontend/FrontendApplication.h"

#include <algorithm>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>
#include <miniz.h>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/BackendLifecycleController.h"
#include "Frontend/Control/ConfigManager.h"
#include "Frontend/Control/RecordingController.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SettingsController.h"
#include "Frontend/Control/StorageScriptController.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/GL/GLLoader.h"
#include "Frontend/GUI/ConsoleWindow.h"
#include "Frontend/GUI/ControlWindow.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/DebuggerHost.h"
#include "Frontend/GUI/IDEWindow.h"
#include "Frontend/GUI/LCDWindow.h"
#include "Frontend/GUI/Layout/LayoutStrategy.h"
#include "Frontend/GUI/MIDI/MIDIWorkspaceWindow.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/ScriptConsoleWindow.h"
#include "Frontend/GUI/SIDViewerWindow.h"
#include "Frontend/GUI/Style/FontLoader.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/GUI/UIModules.h"
#include "Frontend/GUI/Video/SIDWindowFrameGrabber.h"
#include "Frontend/GUI/Video/VideoRenderSurface.h"
#include "Frontend/GUI/Video/VRAMViewerWindow.h"
#include "Frontend/Platform/PlatformAppRuntime.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Frontend/Platform/PlatformHooks.h"
#include "Frontend/PlatformBootstrap.h"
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
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);

    const auto windowFlags = static_cast<SDL_WindowFlags>(
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_MAXIMIZED);
    int initWidth = kDefaultWindowWidth;
    int initHeight = kDefaultWindowHeight;
    SDL_Rect usableBounds{};
    const SDL_DisplayID primaryDisplay = SDL_GetPrimaryDisplay();
    if (primaryDisplay != 0 && SDL_GetDisplayUsableBounds(primaryDisplay, &usableBounds) &&
        usableBounds.w > 0 && usableBounds.h > 0) {
        initWidth = std::min(initWidth, usableBounds.w);
        initHeight = std::min(initHeight, usableBounds.h);
    }
    window_ = SDL_CreateWindow("65C02 Simulator " PROJECT_VERSION,
                               initWidth, initHeight, windowFlags);
    if (window_ == nullptr) {
        Core::Logger::Error("Failed to create window: {}", SDL_GetError());
        return false;
    }

    std::vector<uint8_t> iconPixels(kIconRawSize);
    auto iconDstLen = static_cast<mz_ulong>(iconPixels.size());
    if (mz_uncompress(iconPixels.data(), &iconDstLen, kIconCompressedData,
                      static_cast<mz_ulong>(sizeof(kIconCompressedData))) == MZ_OK &&
        iconDstLen == kIconRawSize) {
        SDL_Surface* icon = SDL_CreateSurfaceFrom(static_cast<int>(kIconWidth), static_cast<int>(kIconHeight),
                                                  SDL_PIXELFORMAT_RGBA32, iconPixels.data(),
                                                  static_cast<int>(kIconWidth * 4U));
        if (icon != nullptr) {
            SDL_SetWindowIcon(window_, icon);
            SDL_DestroySurface(icon);
        }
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

    ImGui::StyleColorsDark();
    SetupImGuiStyle();
    SetupModernStyle();
    GUI::FontLoader::SetupFont();

    styleBasis_ = std::make_unique<GUI::LayoutStyleBasis>();
    styleBasis_->compactStyle = ImGui::GetStyle();
    styleBasis_->compactFontScale = kDefaultFontScale;
    styleBasis_->desktopStyle = ImGui::GetStyle();
    styleBasis_->desktopFontScale = kDefaultFontScale;

    ImGui_ImplSDL3_InitForOpenGL(window_, glContext_);
    ImGui_ImplOpenGL3_Init(Platform::DefaultGLSLVersion());
}

bool FrontendApplication::Initialize(const Args& args) {
    if (!InitializeSDL()) {
        return false;
    }

    state_ = std::make_unique<Control::AppState>();
    Control::ConfigManager::Init(state_->emulation, state_->crt);
    state_->sdk.ignoreMissingPermanently = state_->emulation.ignoreMissingSdk;
    state_->sdk.ignoreOutdatedPermanently = state_->emulation.ignoreOutdatedSdk;
    state_->cachedSidSampleRate = Control::kDefaultSidSampleRate;

    recording_ = std::make_unique<Control::RecordingController>();
    lifecycle_ = std::make_unique<Control::BackendLifecycleController>(*state_, recording_.get());
    romCartridge_ = std::make_unique<Control::RomCartridgeController>(*state_, *lifecycle_);
    storage_ = std::make_unique<Control::StorageScriptController>(*state_, *lifecycle_);
    settings_ = std::make_unique<Control::SettingsController>(*state_, *storage_);

    videoSurface_ = std::make_unique<GUI::VideoRenderSurface>();
    debuggerHost_ = std::make_unique<GUI::DebuggerHost>();
    controlPanel_ = std::make_unique<GUI::ControlPanel>();
    lcdPanel_ = std::make_unique<GUI::LCDPanel>();
    consolePanel_ = std::make_unique<GUI::ConsolePanel>();
    scriptConsolePanel_ = std::make_unique<GUI::ScriptConsolePanel>();
    sidPanel_ = std::make_unique<GUI::SIDViewerPanel>();
    vramPanel_ = std::make_unique<GUI::VRAMViewerPanel>();
    idePanel_ = std::make_unique<GUI::IDEPanel>();
    midiPanel_ = std::make_unique<GUI::MIDIWorkspacePanel>();

    PlatformBootstrap::ConfigureGuiServices(*state_, *romCartridge_, *storage_);
    InitializeImGui();

    if (!args.romPath.empty()) {
        state_->rom.bin = args.romPath;
    }

    Platform::TrimProcessMemory();
    return true;
}

void FrontendApplication::HandleWindowCloseRequested() {
    if (romCartridge_) {
        romCartridge_->PromptOrExecuteCartridgeAction(Control::PendingCartridgeAction::Exit);
    }
    if (!romCartridge_ || (state_ && state_->requestExit)) {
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
    if (Control::ConfigManager::CheckAutoReload(state_->emulation, state_->crt)) {
        settings_->ApplyToBackend();
        settings_->CaptureSavedSnapshot();
    }

    HandleSDLEvents();

    if (state_->requestExit) {
        done_ = true;
    }

    lifecycle_->TickBackendSync(SDL_GetTicks());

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

    GUI::PopupManager::ModalContext modalCtx{
        .backend = state_->backend.get(),
        .backendError = state_->lastBackendError,
        .popups = state_->popups,
        .update = state_->update,
        .sdk = state_->sdk,
        .emulation = state_->emulation,
        .crt = state_->crt,
        .romCartridge = *romCartridge_,
        .storage = *storage_,
        .lifecycle = *lifecycle_,
        .cachedSidSampleRate = state_->cachedSidSampleRate,
        .uiScale = state_->render.uiScale,
        .requestExit = state_->requestExit,
    };
    GUI::PopupManager::DrawModals(modalCtx);

    GUI::DebuggerContext debuggerCtx{
        .backend = state_->backend.get(),
        .rom = state_->rom,
        .emulation = state_->emulation,
        .crt = state_->crt,
        .debugger = state_->debugger,
        .popups = state_->popups,
        .script = state_->script,
        .lifecycle = *lifecycle_,
        .romCartridge = *romCartridge_,
        .storage = *storage_,
        .settings = *settings_,
        .uiScale = state_->render.uiScale,
    };

    GUI::WorkspacePanels panels{
        .controlPanel = *controlPanel_,
        .lcdPanel = *lcdPanel_,
        .vramPanel = *vramPanel_,
        .sidPanel = *sidPanel_,
        .consolePanel = *consolePanel_,
        .scriptConsolePanel = *scriptConsolePanel_,
        .debuggerHost = *debuggerHost_,
        .ide = *idePanel_,
        .midi = *midiPanel_,
        .videoSurface = *videoSurface_,
    };
    GUI::WorkspaceContext wsCtx{
        .backend = state_->backend.get(),
        .rom = state_->rom,
        .emulation = state_->emulation,
        .script = state_->script,
        .sdk = state_->sdk,
        .ide = state_->ide,
        .render = state_->render,
        .crt = state_->crt,
        .debugger = state_->debugger,
        .popups = state_->popups,
        .romCartridge = *romCartridge_,
        .storage = *storage_,
        .recording = *recording_,
        .settings = *settings_,
        .lifecycle = *lifecycle_,
        .debuggerCtx = debuggerCtx,
    };
    Frontend::DrawGUIWindows(wsCtx, panels, layout, metrics, windowFlags);

    ImGui::Render();
    const ImGuiIO& imguiIo = ImGui::GetIO();
    glViewport(0, 0,
               static_cast<int>(imguiIo.DisplaySize.x * imguiIo.DisplayFramebufferScale.x),
               static_cast<int>(imguiIo.DisplaySize.y * imguiIo.DisplayFramebufferScale.y));
    glClearColor(0.0F, 0.0F, 0.0F, 1.00F);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    recording_->Update(*state_, videoSurface_->GetFrameSource(), [this]() {
        GUI::SIDWindowFrameGrabber::CaptureSIDWindow(
            *videoSurface_,
            ImVec2(state_->render.sidWindowPos[0], state_->render.sidWindowPos[1]),
            ImVec2(state_->render.sidWindowSize[0], state_->render.sidWindowSize[1]));
    });

    SDL_GL_SwapWindow(window_);

    romCartridge_->EnsureStartedWithInitialRom();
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
        Control::ConfigManager::Save(state_->emulation, state_->crt);
    }
    if (lifecycle_) {
        lifecycle_->DestroyBackend();
    }
    Platform::ClearPendingCallbacks();

    // Release GL resources owned by panels and surface while the GL context is still active.
    debuggerHost_.reset();
    controlPanel_.reset();
    lcdPanel_.reset();
    consolePanel_.reset();
    scriptConsolePanel_.reset();
    sidPanel_.reset();
    vramPanel_.reset();
    idePanel_.reset();
    midiPanel_.reset();
    if (videoSurface_) {
        videoSurface_->Destroy();
        videoSurface_.reset();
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

    PlatformBootstrap::ShutdownServices();
}

int FrontendApplication::Run(const Args& args) {
    if (!Initialize(args)) {
        return -1;
    }

    Platform::MainLoopCallbacks callbacks{
        .tickFrame = [this]() { TickFrame(); },
        .isEmulationActive = [this]() { return IsEmulationActive(); },
        .shouldExit = [this]() { return done_; },
        .onEvent =
            [this](const SDL_Event& event) {
                if (ImGui::GetCurrentContext() != nullptr) {
                    ImGui_ImplSDL3_ProcessEvent(&event);
                }
            },
        .onWindowCloseRequested = [this]() { HandleWindowCloseRequested(); },
        .onAbortImGuiFrame =
            []() {
                if (ImGui::GetCurrentContext() != nullptr) {
                    ImGui::EndFrame();
                }
            },
        .onUnhandledException =
            [this](std::string_view err) {
                if (lifecycle_) {
                    lifecycle_->DestroyBackend();
                    lifecycle_->TriggerBackendError(err, true);
                }
            },
        .onShutdown = [this]() { Shutdown(); },
    };

    Platform::RunMainLoop(window_, std::move(callbacks));
    return 0;
}

}  // namespace Frontend
