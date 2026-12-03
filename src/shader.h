// GLSL program loaded from vertex + fragment shader files
#pragma once
#include "gl_loader.h"
#include "mathlib.h"
#include <string>
#include <unordered_map>

class Shader {
public:
    GLuint id = 0;
    bool load(const std::string& vertPath, const std::string& fragPath, std::string& err);
    void use() const { glUseProgram(id); }
    GLint loc(const char* name);
    void set(const char* n, int v) { glUniform1i(loc(n), v); }
    void set(const char* n, float v) { glUniform1f(loc(n), v); }
    void set(const char* n, vec3 v) { glUniform3f(loc(n), v.x, v.y, v.z); }
    void set(const char* n, float x, float y) { glUniform2f(loc(n), x, y); }
    void set(const char* n, const mat4& m) { glUniformMatrix4fv(loc(n), 1, GL_FALSE, m.m); }

private:
    std::unordered_map<std::string, GLint> cache;
};
