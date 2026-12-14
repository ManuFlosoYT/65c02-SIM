#include "Frontend/Platform/PlatformCapabilities.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <string>

namespace Frontend::Platform {

bool SupportsLocalRecording() noexcept { return false; }
bool SupportsIDE() noexcept { return false; }
bool SupportsAutoReload() noexcept { return false; }
bool SupportsESP8266() noexcept { return false; }
bool SupportsCartridgeExport() noexcept { return false; }
bool SupportsScripts() noexcept { return false; }
bool SupportsDebugSymbols() noexcept { return false; }
bool SupportsSDKUpdates() noexcept { return false; }
bool SupportsLocalFilesystem() noexcept { return false; }
const char* DefaultGLSLVersion() noexcept { return "#version 100"; }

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
