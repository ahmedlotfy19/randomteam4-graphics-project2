// A small OpenGL 3.3 loader (no external libraries).
//
// Windows' opengl32.dll only gives us the very old OpenGL 1.1 functions. Every newer function
// (buffers, shaders, vertex arrays...) has to be looked up by name at run time from the graphics
// driver. For each function we use, this file declares:
//   1. a function-pointer type, e.g.  PFN_glGenBuffers
//   2. a variable of that type with the normal OpenGL name, e.g.  glGenBuffers
// createGLContext() fills in all these variables, after which they can be called like normal functions.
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

// OpenGL constants that are newer than OpenGL 1.1 (values come from the OpenGL specification)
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

// ---- buffers
typedef void (APIENTRY* PFN_glGenBuffers)(GLsizei n, GLuint* buffers);
typedef void (APIENTRY* PFN_glDeleteBuffers)(GLsizei n, const GLuint* buffers);
typedef void (APIENTRY* PFN_glBindBuffer)(GLenum target, GLuint buffer);
typedef void (APIENTRY* PFN_glBufferData)(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
typedef void (APIENTRY* PFN_glBufferSubData)(GLenum target, GLintptr offset, GLsizeiptr size, const void* data);
extern PFN_glGenBuffers glGenBuffers;
extern PFN_glDeleteBuffers glDeleteBuffers;
extern PFN_glBindBuffer glBindBuffer;
extern PFN_glBufferData glBufferData;
extern PFN_glBufferSubData glBufferSubData;

// ---- vertex arrays
typedef void (APIENTRY* PFN_glGenVertexArrays)(GLsizei n, GLuint* arrays);
typedef void (APIENTRY* PFN_glDeleteVertexArrays)(GLsizei n, const GLuint* arrays);
typedef void (APIENTRY* PFN_glBindVertexArray)(GLuint array);
typedef void (APIENTRY* PFN_glEnableVertexAttribArray)(GLuint index);
typedef void (APIENTRY* PFN_glVertexAttribPointer)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void* pointer);
extern PFN_glGenVertexArrays glGenVertexArrays;
extern PFN_glDeleteVertexArrays glDeleteVertexArrays;
extern PFN_glBindVertexArray glBindVertexArray;
extern PFN_glEnableVertexAttribArray glEnableVertexAttribArray;
extern PFN_glVertexAttribPointer glVertexAttribPointer;

// ---- shaders and programs
typedef GLuint (APIENTRY* PFN_glCreateShader)(GLenum type);
typedef void (APIENTRY* PFN_glDeleteShader)(GLuint shader);
typedef void (APIENTRY* PFN_glShaderSource)(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length);
typedef void (APIENTRY* PFN_glCompileShader)(GLuint shader);
typedef void (APIENTRY* PFN_glGetShaderiv)(GLuint shader, GLenum pname, GLint* params);
typedef void (APIENTRY* PFN_glGetShaderInfoLog)(GLuint shader, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
typedef GLuint (APIENTRY* PFN_glCreateProgram)(void);
typedef void (APIENTRY* PFN_glDeleteProgram)(GLuint program);
typedef void (APIENTRY* PFN_glAttachShader)(GLuint program, GLuint shader);
typedef void (APIENTRY* PFN_glLinkProgram)(GLuint program);
typedef void (APIENTRY* PFN_glGetProgramiv)(GLuint program, GLenum pname, GLint* params);
typedef void (APIENTRY* PFN_glGetProgramInfoLog)(GLuint program, GLsizei bufSize, GLsizei* length, GLchar* infoLog);
typedef void (APIENTRY* PFN_glUseProgram)(GLuint program);
extern PFN_glCreateShader glCreateShader;
extern PFN_glDeleteShader glDeleteShader;
extern PFN_glShaderSource glShaderSource;
extern PFN_glCompileShader glCompileShader;
extern PFN_glGetShaderiv glGetShaderiv;
extern PFN_glGetShaderInfoLog glGetShaderInfoLog;
extern PFN_glCreateProgram glCreateProgram;
extern PFN_glDeleteProgram glDeleteProgram;
extern PFN_glAttachShader glAttachShader;
extern PFN_glLinkProgram glLinkProgram;
extern PFN_glGetProgramiv glGetProgramiv;
extern PFN_glGetProgramInfoLog glGetProgramInfoLog;
extern PFN_glUseProgram glUseProgram;

// ---- uniforms (values sent to the shaders)
typedef GLint (APIENTRY* PFN_glGetUniformLocation)(GLuint program, const GLchar* name);
typedef void (APIENTRY* PFN_glUniform1i)(GLint location, GLint v0);
typedef void (APIENTRY* PFN_glUniform1f)(GLint location, GLfloat v0);
typedef void (APIENTRY* PFN_glUniform2f)(GLint location, GLfloat v0, GLfloat v1);
typedef void (APIENTRY* PFN_glUniform3f)(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
typedef void (APIENTRY* PFN_glUniformMatrix4fv)(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
extern PFN_glGetUniformLocation glGetUniformLocation;
extern PFN_glUniform1i glUniform1i;
extern PFN_glUniform1f glUniform1f;
extern PFN_glUniform2f glUniform2f;
extern PFN_glUniform3f glUniform3f;
extern PFN_glUniformMatrix4fv glUniformMatrix4fv;

// ---- textures
typedef void (APIENTRY* PFN_glActiveTexture)(GLenum texture);
typedef void (APIENTRY* PFN_glGenerateMipmap)(GLenum target);
extern PFN_glActiveTexture glActiveTexture;
extern PFN_glGenerateMipmap glGenerateMipmap;

// Creates an OpenGL 3.3 core context for the window (with 4x anti-aliasing when available)
// and loads all the functions above. On failure it returns false and writes a message into err.
bool createGLContext(HWND hwnd, HDC& dc, HGLRC& rc, char* err, int errLen);
