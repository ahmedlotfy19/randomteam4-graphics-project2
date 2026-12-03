#include "shader.h"
#include <fstream>
#include <sstream>
#include <vector>

static bool readFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream ss; ss << in.rdbuf(); out = ss.str();
    return true;
}

static GLuint compile(GLenum type, const std::string& src, const std::string& name, std::string& err) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint n = 0; glGetShaderiv(s, GL_INFO_LOG_LENGTH, &n);
        std::vector<char> log(n + 1, 0); glGetShaderInfoLog(s, n, nullptr, log.data());
        err = name + ":\n" + log.data();
        glDeleteShader(s);
        return 0;
    }
    return s;
}

bool Shader::load(const std::string& vertPath, const std::string& fragPath, std::string& err) {
    std::string vs, fs;
    if (!readFile(vertPath, vs)) { err = "Cannot read " + vertPath; return false; }
    if (!readFile(fragPath, fs)) { err = "Cannot read " + fragPath; return false; }
    GLuint v = compile(GL_VERTEX_SHADER, vs, vertPath, err); if (!v) return false;
    GLuint f = compile(GL_FRAGMENT_SHADER, fs, fragPath, err); if (!f) return false;
    id = glCreateProgram();
    glAttachShader(id, v); glAttachShader(id, f);
    glLinkProgram(id);
    glDeleteShader(v); glDeleteShader(f);
    GLint ok = 0; glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint n = 0; glGetProgramiv(id, GL_INFO_LOG_LENGTH, &n);
        std::vector<char> log(n + 1, 0); glGetProgramInfoLog(id, n, nullptr, log.data());
        err = "Link error:\n" + std::string(log.data());
        return false;
    }
    return true;
}

GLint Shader::loc(const char* name) {
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    GLint l = glGetUniformLocation(id, name);
    cache[name] = l;
    return l;
}
