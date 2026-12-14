#pragma once

#include <string>
#include <string_view>

namespace Frontend::GL {

[[nodiscard]] std::string AdaptShaderSource(std::string_view source, bool isFragment);

}  // namespace Frontend::GL
