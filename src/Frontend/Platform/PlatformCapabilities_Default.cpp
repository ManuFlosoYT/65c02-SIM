#include "Frontend/Platform/PlatformCapabilities.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <string>

namespace Frontend::Platform {

bool SupportsLocalRecording() noexcept { return true; }
bool SupportsIDE() noexcept { return true; }
bool SupportsAutoReload() noexcept { return true; }
bool SupportsESP8266() noexcept { return true; }
bool SupportsCartridgeExport() noexcept { return true; }
bool SupportsScripts() noexcept { return true; }
bool SupportsDebugSymbols() noexcept { return true; }
bool SupportsSDKUpdates() noexcept { return true; }
bool SupportsLocalFilesystem() noexcept { return true; }
const char* DefaultGLSLVersion() noexcept { return "#version 130"; }

void StartTextInput() noexcept {
    if (SDL_Window* win = SDL_GetKeyboardFocus(); win != nullptr) {
        SDL_StartTextInput(win);
    }
}

void SetClipboardText(std::string_view text) noexcept {
    std::string nullTerminated(text);
    SDL_SetClipboardText(nullTerminated.c_str());
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui::SetClipboardText(nullTerminated.c_str());
    }
}

}  // namespace Frontend::Platform
