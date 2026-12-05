#pragma once

#include <cstddef>
#include <cstdint>

#if !defined(__gl3_h_) && !defined(GL_ES_VERSION_3_0)
using GLboolean = unsigned char;
using GLenum = unsigned int;
using GLbitfield = unsigned int;
using GLint = int;
using GLuint = unsigned int;
using GLsizei = int;
using GLfloat = float;
using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
#endif

#if defined(_WIN32)
#define GL_LOADER_APIENTRY __stdcall
#else
#define GL_LOADER_APIENTRY
#endif

#ifndef GL_FALSE
#define GL_FALSE 0
#endif
#ifndef GL_TRUE
#define GL_TRUE 1
#endif
#ifndef GL_TRIANGLES
#define GL_TRIANGLES 0x0004
#endif
#ifndef GL_UNSIGNED_BYTE
#define GL_UNSIGNED_BYTE 0x1401
#endif
#ifndef GL_FLOAT
#define GL_FLOAT 0x1406
#endif
#ifndef GL_RGB
#define GL_RGB 0x1907
#endif
#ifndef GL_RGBA
#define GL_RGBA 0x1908
#endif
#ifndef GL_TEXTURE_2D
#define GL_TEXTURE_2D 0x0DE1
#endif
#ifndef GL_TEXTURE_WIDTH
#define GL_TEXTURE_WIDTH 0x1000
#endif
#ifndef GL_TEXTURE_HEIGHT
#define GL_TEXTURE_HEIGHT 0x1001
#endif
#ifndef GL_TEXTURE_MAG_FILTER
#define GL_TEXTURE_MAG_FILTER 0x2800
#endif
#ifndef GL_TEXTURE_MIN_FILTER
#define GL_TEXTURE_MIN_FILTER 0x2801
#endif
#ifndef GL_TEXTURE_WRAP_S
#define GL_TEXTURE_WRAP_S 0x2802
#endif
#ifndef GL_TEXTURE_WRAP_T
#define GL_TEXTURE_WRAP_T 0x2803
#endif
#ifndef GL_NEAREST
#define GL_NEAREST 0x2600
#endif
#ifndef GL_LINEAR
#define GL_LINEAR 0x2601
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW 0x88E4
#endif
#ifndef GL_STREAM_READ
#define GL_STREAM_READ 0x88E1
#endif
#ifndef GL_READ_ONLY
#define GL_READ_ONLY 0x88B8
#endif
#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER 0x88EB
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_COLOR_BUFFER_BIT
#define GL_COLOR_BUFFER_BIT 0x00004000
#endif
#ifndef GL_SCISSOR_TEST
#define GL_SCISSOR_TEST 0x0C11
#endif
#ifndef GL_VIEWPORT
#define GL_VIEWPORT 0x0BA2
#endif
#ifndef GL_PACK_ALIGNMENT
#define GL_PACK_ALIGNMENT 0x0D05
#endif

namespace Frontend::GL {

bool LoadFunctions();

namespace Detail {

inline void(GL_LOADER_APIENTRY* p_glActiveTexture)(GLenum texture) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glAttachShader)(GLuint program, GLuint shader) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glBindBuffer)(GLenum target, GLuint buffer) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glBindFramebuffer)(GLenum target, GLuint framebuffer) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glBindTexture)(GLenum target, GLuint texture) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glBindVertexArray)(GLuint array) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glBlitFramebuffer)(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0,
                                                     GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask,
                                                     GLenum filter) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glBufferData)(GLenum target, GLsizeiptr size, const void* data, GLenum usage) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glClear)(GLbitfield mask) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glClearColor)(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glCompileShader)(GLuint shader) = nullptr;
inline GLuint(GL_LOADER_APIENTRY* p_glCreateProgram)() = nullptr;
inline GLuint(GL_LOADER_APIENTRY* p_glCreateShader)(GLenum type) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDeleteBuffers)(GLsizei n, const GLuint* buffers) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDeleteFramebuffers)(GLsizei n, const GLuint* framebuffers) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDeleteProgram)(GLuint program) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDeleteShader)(GLuint shader) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDeleteTextures)(GLsizei n, const GLuint* textures) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDeleteVertexArrays)(GLsizei n, const GLuint* arrays) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDisable)(GLenum cap) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glDrawArrays)(GLenum mode, GLint first, GLsizei count) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glEnable)(GLenum cap) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glEnableVertexAttribArray)(GLuint index) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glFramebufferTexture2D)(GLenum target, GLenum attachment, GLenum textarget,
                                                          GLuint texture, GLint level) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGenBuffers)(GLsizei n, GLuint* buffers) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGenFramebuffers)(GLsizei n, GLuint* framebuffers) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGenTextures)(GLsizei n, GLuint* textures) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGenVertexArrays)(GLsizei n, GLuint* arrays) = nullptr;
inline GLint(GL_LOADER_APIENTRY* p_glGetAttribLocation)(GLuint program, const GLchar* name) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetIntegerv)(GLenum pname, GLint* data) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetProgramInfoLog)(GLuint program, GLsizei bufSize, GLsizei* length,
                                                       GLchar* infoLog) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetProgramiv)(GLuint program, GLenum pname, GLint* params) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetShaderInfoLog)(GLuint shader, GLsizei bufSize, GLsizei* length,
                                                      GLchar* infoLog) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetShaderiv)(GLuint shader, GLenum pname, GLint* params) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetTexImage)(GLenum target, GLint level, GLenum format, GLenum type,
                                                 void* pixels) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glGetTexLevelParameteriv)(GLenum target, GLint level, GLenum pname,
                                                            GLint* params) = nullptr;
inline GLint(GL_LOADER_APIENTRY* p_glGetUniformLocation)(GLuint program, const GLchar* name) = nullptr;
inline GLboolean(GL_LOADER_APIENTRY* p_glIsEnabled)(GLenum cap) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glLinkProgram)(GLuint program) = nullptr;
inline void*(GL_LOADER_APIENTRY* p_glMapBuffer)(GLenum target, GLenum access) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glPixelStorei)(GLenum pname, GLint param) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glShaderSource)(GLuint shader, GLsizei count, const GLchar* const* string,
                                                  const GLint* length) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glTexImage2D)(GLenum target, GLint level, GLint internalformat, GLsizei width,
                                                GLsizei height, GLint border, GLenum format, GLenum type,
                                                const void* pixels) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glTexParameteri)(GLenum target, GLenum pname, GLint param) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glTexSubImage2D)(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                                   GLsizei width, GLsizei height, GLenum format, GLenum type,
                                                   const void* pixels) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glUniform1f)(GLint location, GLfloat v0) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glUniform1i)(GLint location, GLint v0) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glUniform2f)(GLint location, GLfloat v0, GLfloat v1) = nullptr;
inline GLboolean(GL_LOADER_APIENTRY* p_glUnmapBuffer)(GLenum target) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glUseProgram)(GLuint program) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glVertexAttribPointer)(GLuint index, GLint size, GLenum type, GLboolean normalized,
                                                         GLsizei stride, const void* pointer) = nullptr;
inline void(GL_LOADER_APIENTRY* p_glViewport)(GLint x, GLint y, GLsizei width, GLsizei height) = nullptr;

}  // namespace Detail

}  // namespace Frontend::GL

#ifndef GLLOADER_NO_MACROS
#define glActiveTexture Frontend::GL::Detail::p_glActiveTexture
#define glAttachShader Frontend::GL::Detail::p_glAttachShader
#define glBindBuffer Frontend::GL::Detail::p_glBindBuffer
#define glBindFramebuffer Frontend::GL::Detail::p_glBindFramebuffer
#define glBindTexture Frontend::GL::Detail::p_glBindTexture
#define glBindVertexArray Frontend::GL::Detail::p_glBindVertexArray
#define glBlitFramebuffer Frontend::GL::Detail::p_glBlitFramebuffer
#define glBufferData Frontend::GL::Detail::p_glBufferData
#define glClear Frontend::GL::Detail::p_glClear
#define glClearColor Frontend::GL::Detail::p_glClearColor
#define glCompileShader Frontend::GL::Detail::p_glCompileShader
#define glCreateProgram Frontend::GL::Detail::p_glCreateProgram
#define glCreateShader Frontend::GL::Detail::p_glCreateShader
#define glDeleteBuffers Frontend::GL::Detail::p_glDeleteBuffers
#define glDeleteFramebuffers Frontend::GL::Detail::p_glDeleteFramebuffers
#define glDeleteProgram Frontend::GL::Detail::p_glDeleteProgram
#define glDeleteShader Frontend::GL::Detail::p_glDeleteShader
#define glDeleteTextures Frontend::GL::Detail::p_glDeleteTextures
#define glDeleteVertexArrays Frontend::GL::Detail::p_glDeleteVertexArrays
#define glDisable Frontend::GL::Detail::p_glDisable
#define glDrawArrays Frontend::GL::Detail::p_glDrawArrays
#define glEnable Frontend::GL::Detail::p_glEnable
#define glEnableVertexAttribArray Frontend::GL::Detail::p_glEnableVertexAttribArray
#define glFramebufferTexture2D Frontend::GL::Detail::p_glFramebufferTexture2D
#define glGenBuffers Frontend::GL::Detail::p_glGenBuffers
#define glGenFramebuffers Frontend::GL::Detail::p_glGenFramebuffers
#define glGenTextures Frontend::GL::Detail::p_glGenTextures
#define glGenVertexArrays Frontend::GL::Detail::p_glGenVertexArrays
#define glGetAttribLocation Frontend::GL::Detail::p_glGetAttribLocation
#define glGetIntegerv Frontend::GL::Detail::p_glGetIntegerv
#define glGetProgramInfoLog Frontend::GL::Detail::p_glGetProgramInfoLog
#define glGetProgramiv Frontend::GL::Detail::p_glGetProgramiv
#define glGetShaderInfoLog Frontend::GL::Detail::p_glGetShaderInfoLog
#define glGetShaderiv Frontend::GL::Detail::p_glGetShaderiv
#define glGetTexImage Frontend::GL::Detail::p_glGetTexImage
#define glGetTexLevelParameteriv Frontend::GL::Detail::p_glGetTexLevelParameteriv
#define glGetUniformLocation Frontend::GL::Detail::p_glGetUniformLocation
#define glIsEnabled Frontend::GL::Detail::p_glIsEnabled
#define glLinkProgram Frontend::GL::Detail::p_glLinkProgram
#define glMapBuffer Frontend::GL::Detail::p_glMapBuffer
#define glPixelStorei Frontend::GL::Detail::p_glPixelStorei
#define glShaderSource Frontend::GL::Detail::p_glShaderSource
#define glTexImage2D Frontend::GL::Detail::p_glTexImage2D
#define glTexParameteri Frontend::GL::Detail::p_glTexParameteri
#define glTexSubImage2D Frontend::GL::Detail::p_glTexSubImage2D
#define glUniform1f Frontend::GL::Detail::p_glUniform1f
#define glUniform1i Frontend::GL::Detail::p_glUniform1i
#define glUniform2f Frontend::GL::Detail::p_glUniform2f
#define glUnmapBuffer Frontend::GL::Detail::p_glUnmapBuffer
#define glUseProgram Frontend::GL::Detail::p_glUseProgram
#define glVertexAttribPointer Frontend::GL::Detail::p_glVertexAttribPointer
#define glViewport Frontend::GL::Detail::p_glViewport
#endif
