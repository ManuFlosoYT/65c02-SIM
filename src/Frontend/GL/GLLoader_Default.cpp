#define GLLOADER_NO_MACROS
#include "Frontend/GL/GLLoader.h"

#include <SDL3/SDL_video.h>
#include <bit>

#include "Hardware/Core/Logger.h"

namespace Frontend::GL {

namespace {

template <typename FnPtr>
bool LoadProc(FnPtr& outPtr, const char* name) {
    SDL_FunctionPointer proc = SDL_GL_GetProcAddress(name);
    if (proc == nullptr) {
        Core::Logger::Error("Failed to load OpenGL function: {}", name);
        return false;
    }
    outPtr = std::bit_cast<FnPtr>(proc);
    return true;
}

}  // namespace

bool LoadFunctions() {
    bool ok = true;
    ok = LoadProc(Detail::p_glActiveTexture, "glActiveTexture") && ok;
    ok = LoadProc(Detail::p_glAttachShader, "glAttachShader") && ok;
    ok = LoadProc(Detail::p_glBindBuffer, "glBindBuffer") && ok;
    ok = LoadProc(Detail::p_glBindFramebuffer, "glBindFramebuffer") && ok;
    ok = LoadProc(Detail::p_glBindTexture, "glBindTexture") && ok;
    ok = LoadProc(Detail::p_glBindVertexArray, "glBindVertexArray") && ok;
    ok = LoadProc(Detail::p_glBlitFramebuffer, "glBlitFramebuffer") && ok;
    ok = LoadProc(Detail::p_glBufferData, "glBufferData") && ok;
    ok = LoadProc(Detail::p_glClear, "glClear") && ok;
    ok = LoadProc(Detail::p_glClearColor, "glClearColor") && ok;
    ok = LoadProc(Detail::p_glCompileShader, "glCompileShader") && ok;
    ok = LoadProc(Detail::p_glCreateProgram, "glCreateProgram") && ok;
    ok = LoadProc(Detail::p_glCreateShader, "glCreateShader") && ok;
    ok = LoadProc(Detail::p_glDeleteBuffers, "glDeleteBuffers") && ok;
    ok = LoadProc(Detail::p_glDeleteFramebuffers, "glDeleteFramebuffers") && ok;
    ok = LoadProc(Detail::p_glDeleteProgram, "glDeleteProgram") && ok;
    ok = LoadProc(Detail::p_glDeleteShader, "glDeleteShader") && ok;
    ok = LoadProc(Detail::p_glDeleteTextures, "glDeleteTextures") && ok;
    ok = LoadProc(Detail::p_glDeleteVertexArrays, "glDeleteVertexArrays") && ok;
    ok = LoadProc(Detail::p_glDisable, "glDisable") && ok;
    ok = LoadProc(Detail::p_glDrawArrays, "glDrawArrays") && ok;
    ok = LoadProc(Detail::p_glEnable, "glEnable") && ok;
    ok = LoadProc(Detail::p_glEnableVertexAttribArray, "glEnableVertexAttribArray") && ok;
    ok = LoadProc(Detail::p_glFramebufferTexture2D, "glFramebufferTexture2D") && ok;
    ok = LoadProc(Detail::p_glGenBuffers, "glGenBuffers") && ok;
    ok = LoadProc(Detail::p_glGenFramebuffers, "glGenFramebuffers") && ok;
    ok = LoadProc(Detail::p_glGenTextures, "glGenTextures") && ok;
    ok = LoadProc(Detail::p_glGenVertexArrays, "glGenVertexArrays") && ok;
    ok = LoadProc(Detail::p_glGetAttribLocation, "glGetAttribLocation") && ok;
    ok = LoadProc(Detail::p_glGetIntegerv, "glGetIntegerv") && ok;
    ok = LoadProc(Detail::p_glGetProgramInfoLog, "glGetProgramInfoLog") && ok;
    ok = LoadProc(Detail::p_glGetProgramiv, "glGetProgramiv") && ok;
    ok = LoadProc(Detail::p_glGetShaderInfoLog, "glGetShaderInfoLog") && ok;
    ok = LoadProc(Detail::p_glGetShaderiv, "glGetShaderiv") && ok;
    ok = LoadProc(Detail::p_glGetTexImage, "glGetTexImage") && ok;
    ok = LoadProc(Detail::p_glGetTexLevelParameteriv, "glGetTexLevelParameteriv") && ok;
    ok = LoadProc(Detail::p_glGetUniformLocation, "glGetUniformLocation") && ok;
    ok = LoadProc(Detail::p_glIsEnabled, "glIsEnabled") && ok;
    ok = LoadProc(Detail::p_glLinkProgram, "glLinkProgram") && ok;
    ok = LoadProc(Detail::p_glMapBuffer, "glMapBuffer") && ok;
    ok = LoadProc(Detail::p_glPixelStorei, "glPixelStorei") && ok;
    ok = LoadProc(Detail::p_glShaderSource, "glShaderSource") && ok;
    ok = LoadProc(Detail::p_glTexImage2D, "glTexImage2D") && ok;
    ok = LoadProc(Detail::p_glTexParameteri, "glTexParameteri") && ok;
    ok = LoadProc(Detail::p_glTexSubImage2D, "glTexSubImage2D") && ok;
    ok = LoadProc(Detail::p_glUniform1f, "glUniform1f") && ok;
    ok = LoadProc(Detail::p_glUniform1i, "glUniform1i") && ok;
    ok = LoadProc(Detail::p_glUniform2f, "glUniform2f") && ok;
    ok = LoadProc(Detail::p_glUnmapBuffer, "glUnmapBuffer") && ok;
    ok = LoadProc(Detail::p_glUseProgram, "glUseProgram") && ok;
    ok = LoadProc(Detail::p_glVertexAttribPointer, "glVertexAttribPointer") && ok;
    ok = LoadProc(Detail::p_glViewport, "glViewport") && ok;
    return ok;
}

}  // namespace Frontend::GL
