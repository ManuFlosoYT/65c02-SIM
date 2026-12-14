#pragma once

#include <string_view>

namespace Frontend::Platform {

void StartTextInput() noexcept;
void SetClipboardText(std::string_view text) noexcept;

}  // namespace Frontend::Platform
