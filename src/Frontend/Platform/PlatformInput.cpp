#include "Frontend/Platform/PlatformInput.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <string>

namespace Frontend::Platform {

void StartTextInput() noexcept {
    if (SDL_Window* win = SDL_GetKeyboardFocus(); win != nullptr && !SDL_TextInputActive(win)) {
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
