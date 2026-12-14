#include "Frontend/GL/GLShaderDialect.h"

namespace Frontend::GL {

std::string AdaptShaderSource(std::string_view source, bool /*isFragment*/) {
    std::string finalSrc = "#version 300 es\nprecision highp float;\n";
    std::string body(source);
    const std::size_t verPos = body.find("#version");
    if (verPos != std::string::npos) {
        const std::size_t lineEnd = body.find('\n', verPos);
        if (lineEnd != std::string::npos) {
            body.erase(verPos, lineEnd - verPos + 1);
        }
    }
    finalSrc += body;
    return finalSrc;
}

}  // namespace Frontend::GL
