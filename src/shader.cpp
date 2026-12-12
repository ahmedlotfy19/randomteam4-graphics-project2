// Loads, compiles and links a GLSL shader program from a vertex and a fragment shader file.
#include "shader.h"
#include <fstream>
#include <sstream>
#include <vector>

// Reads a whole text file into a string.
static bool readFile(const std::string& path, std::string& contents) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream buffer;
    buffer << in.rdbuf();
    contents = buffer.str();
    return true;
}

// Compiles one shader. Returns its id, or 0 on error (and puts the error message in 'err').
static GLuint compileShader(GLenum type, const std::string& source, const std::string& fileName, std::string& err) {
    GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        GLint logLength = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> log(logLength + 1, 0);
        glGetShaderInfoLog(shader, logLength, nullptr, log.data());
        err = fileName + ":\n" + log.data();
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool Shader::load(const std::string& vertPath, const std::string& fragPath, std::string& err) {
    std::string vertexSource, fragmentSource;
    if (!readFile(vertPath, vertexSource)) {
        err = "Cannot read " + vertPath;
        return false;
    }
    if (!readFile(fragPath, fragmentSource)) {
        err = "Cannot read " + fragPath;
        return false;
    }

    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexSource, vertPath, err);
    if (!vertexShader) return false;
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource, fragPath, err);
    if (!fragmentShader) return false;

    // link the two shaders into one program
    id = glCreateProgram();
    glAttachShader(id, vertexShader);
    glAttachShader(id, fragmentShader);
    glLinkProgram(id);
    glDeleteShader(vertexShader);     // the program keeps its own copy
    glDeleteShader(fragmentShader);

    GLint success = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &success);
    if (!success) {
        GLint logLength = 0;
        glGetProgramiv(id, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> log(logLength + 1, 0);
        glGetProgramInfoLog(id, logLength, nullptr, log.data());
        err = "Link error:\n" + std::string(log.data());
        return false;
    }
    return true;
}

// Finds where a uniform variable lives in the shader. The answer is remembered,
// because asking OpenGL every frame would be slow.
GLint Shader::loc(const char* name) {
    if (cache.count(name)) return cache[name];
    GLint location = glGetUniformLocation(id, name);
    cache[name] = location;
    return location;
}
