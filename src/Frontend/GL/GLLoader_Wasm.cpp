#define GLLOADER_NO_MACROS
#include <GLES3/gl3.h>
#include "Frontend/GL/GLLoader.h"

namespace Frontend::GL {

bool LoadFunctions() {
    Detail::p_glActiveTexture = ::glActiveTexture;
    Detail::p_glAttachShader = ::glAttachShader;
    Detail::p_glBindBuffer = ::glBindBuffer;
    Detail::p_glBindFramebuffer = ::glBindFramebuffer;
    Detail::p_glBindTexture = ::glBindTexture;
    Detail::p_glBindVertexArray = ::glBindVertexArray;
    Detail::p_glBlitFramebuffer = ::glBlitFramebuffer;
    Detail::p_glBufferData = [](GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
        ::glBufferData(target, static_cast<::GLsizeiptr>(size), data, usage);
    };
    Detail::p_glClear = ::glClear;
    Detail::p_glClearColor = [](GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) {
        ::glClearColor(red, green, blue, alpha);
    };
    Detail::p_glCompileShader = ::glCompileShader;
    Detail::p_glCreateProgram = ::glCreateProgram;
    Detail::p_glCreateShader = ::glCreateShader;
    Detail::p_glDeleteBuffers = ::glDeleteBuffers;
    Detail::p_glDeleteFramebuffers = ::glDeleteFramebuffers;
    Detail::p_glDeleteProgram = ::glDeleteProgram;
    Detail::p_glDeleteShader = ::glDeleteShader;
    Detail::p_glDeleteTextures = ::glDeleteTextures;
    Detail::p_glDeleteVertexArrays = ::glDeleteVertexArrays;
    Detail::p_glDisable = ::glDisable;
    Detail::p_glDrawArrays = ::glDrawArrays;
    Detail::p_glEnable = ::glEnable;
    Detail::p_glEnableVertexAttribArray = ::glEnableVertexAttribArray;
    Detail::p_glFramebufferTexture2D = ::glFramebufferTexture2D;
    Detail::p_glGenBuffers = ::glGenBuffers;
    Detail::p_glGenFramebuffers = ::glGenFramebuffers;
    Detail::p_glGenTextures = ::glGenTextures;
    Detail::p_glGenVertexArrays = ::glGenVertexArrays;
    Detail::p_glGetAttribLocation = ::glGetAttribLocation;
    Detail::p_glGetIntegerv = ::glGetIntegerv;
    Detail::p_glGetProgramInfoLog = ::glGetProgramInfoLog;
    Detail::p_glGetProgramiv = ::glGetProgramiv;
    Detail::p_glGetShaderInfoLog = ::glGetShaderInfoLog;
    Detail::p_glGetShaderiv = ::glGetShaderiv;
    Detail::p_glGetTexImage = [](GLenum, GLint, GLenum, GLenum, void*) {};
    Detail::p_glGetTexLevelParameteriv = [](GLenum, GLint, GLenum, GLint*) {};
    Detail::p_glGetUniformLocation = ::glGetUniformLocation;
    Detail::p_glIsEnabled = ::glIsEnabled;
    Detail::p_glLinkProgram = ::glLinkProgram;
    Detail::p_glMapBuffer = [](GLenum, GLenum) -> void* { return nullptr; };
    Detail::p_glPixelStorei = ::glPixelStorei;
    Detail::p_glShaderSource = [](GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length) {
        ::glShaderSource(shader, count, string, length);
    };
    Detail::p_glTexImage2D = ::glTexImage2D;
    Detail::p_glTexParameteri = ::glTexParameteri;
    Detail::p_glTexSubImage2D = ::glTexSubImage2D;
    Detail::p_glUniform1f = ::glUniform1f;
    Detail::p_glUniform1i = ::glUniform1i;
    Detail::p_glUniform2f = ::glUniform2f;
    Detail::p_glUnmapBuffer = [](GLenum) -> GLboolean { return GL_FALSE; };
    Detail::p_glUseProgram = ::glUseProgram;
    Detail::p_glVertexAttribPointer = ::glVertexAttribPointer;
    Detail::p_glViewport = ::glViewport;
    return true;
}

}  // namespace Frontend::GL
