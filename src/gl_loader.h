// Minimal OpenGL 3.3 core loader (no external libraries): Windows' opengl32 only exports GL 1.1,
// everything newer is fetched with wglGetProcAddress.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <cstddef>

typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

#define GL_ARRAY_BUFFER 0x8892
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_STREAM_DRAW 0x88E0
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_TEXTURE0 0x84C0
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_BGR 0x80E0
#define GL_RGB8 0x8051
#define GL_R8 0x8229
#define GL_RED 0x1903
#define GL_MULTISAMPLE 0x809D
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY 0x84FF

#define GL_FUNCS(X)                                                                                  \
    X(void, glGenBuffers, (GLsizei n, GLuint * buffers))                                             \
    X(void, glDeleteBuffers, (GLsizei n, const GLuint* buffers))                                     \
    X(void, glBindBuffer, (GLenum target, GLuint buffer))                                            \
    X(void, glBufferData, (GLenum target, GLsizeiptr size, const void* data, GLenum usage))          \
    X(void, glBufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void* data))    \
    X(void, glGenVertexArrays, (GLsizei n, GLuint * arrays))                                         \
    X(void, glDeleteVertexArrays, (GLsizei n, const GLuint* arrays))                                 \
    X(void, glBindVertexArray, (GLuint array))                                                       \
    X(void, glEnableVertexAttribArray, (GLuint index))                                               \
    X(void, glVertexAttribPointer, (GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer)) \
    X(GLuint, glCreateShader, (GLenum type))                                                         \
    X(void, glDeleteShader, (GLuint shader))                                                         \
    X(void, glShaderSource, (GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length)) \
    X(void, glCompileShader, (GLuint shader))                                                        \
    X(void, glGetShaderiv, (GLuint shader, GLenum pname, GLint * params))                            \
    X(void, glGetShaderInfoLog, (GLuint shader, GLsizei bufSize, GLsizei * length, GLchar * infoLog)) \
    X(GLuint, glCreateProgram, (void))                                                               \
    X(void, glDeleteProgram, (GLuint program))                                                       \
    X(void, glAttachShader, (GLuint program, GLuint shader))                                         \
    X(void, glLinkProgram, (GLuint program))                                                         \
    X(void, glGetProgramiv, (GLuint program, GLenum pname, GLint * params))                          \
    X(void, glGetProgramInfoLog, (GLuint program, GLsizei bufSize, GLsizei * length, GLchar * infoLog)) \
    X(void, glUseProgram, (GLuint program))                                                          \
    X(GLint, glGetUniformLocation, (GLuint program, const GLchar* name))                             \
    X(void, glUniform1i, (GLint location, GLint v0))                                                 \
    X(void, glUniform1f, (GLint location, GLfloat v0))                                               \
    X(void, glUniform2f, (GLint location, GLfloat v0, GLfloat v1))                                   \
    X(void, glUniform3f, (GLint location, GLfloat v0, GLfloat v1, GLfloat v2))                       \
    X(void, glUniformMatrix4fv, (GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)) \
    X(void, glActiveTexture, (GLenum texture))                                                       \
    X(void, glGenerateMipmap, (GLenum target))

#define GL_DECLARE(ret, name, args) typedef ret(APIENTRY* PFN_##name) args; extern PFN_##name name;
GL_FUNCS(GL_DECLARE)
#undef GL_DECLARE

// Creates a window-bound OpenGL 3.3 core context (with 4x MSAA when available).
bool createGLContext(HWND hwnd, HDC& dc, HGLRC& rc, char* err, int errLen);
