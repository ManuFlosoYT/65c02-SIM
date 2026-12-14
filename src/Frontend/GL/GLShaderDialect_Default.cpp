#include "Frontend/GL/GLShaderDialect.h"

namespace Frontend::GL {

std::string AdaptShaderSource(std::string_view source, bool /*isFragment*/) {
    return std::string(source);
}

}  // namespace Frontend::GL
