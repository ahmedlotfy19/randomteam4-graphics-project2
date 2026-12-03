// Wavefront OBJ/MTL model loading + BMP textures, uploaded to the GPU
#pragma once
#include "gl_loader.h"
#include "mathlib.h"
#include <string>
#include <vector>

// How a material's emission behaves at runtime (chosen from the material name)
enum EmissiveKind { EMIT_STATIC = 0, EMIT_CEILING_PANEL, EMIT_POINT_LAMP, EMIT_SPOT_LAMP };

struct Material {
    std::string name;
    vec3 Kd{1, 1, 1}, Ks{0.3f, 0.3f, 0.3f}, Ke{0, 0, 0};
    float Ns = 32;
    GLuint texture = 0;
    EmissiveKind kind = EMIT_STATIC;
};

struct SubMesh { int firstIndex, indexCount, material; };

struct Model {
    std::string name;
    GLuint vao = 0, vbo = 0, ebo = 0;
    std::vector<Material> materials;
    std::vector<SubMesh> parts;
    vec3 bmin, bmax;   // model-space bounding box
    vec3 center() const { return (bmin + bmax) * 0.5f; }
    float radius() const { return length(bmax - bmin) * 0.5f; }
};

// Returns false (and fills err) when the file cannot be read.
bool loadOBJ(const std::string& path, Model& out, std::string& err);
GLuint loadTextureBMP(const std::string& path);   // cached; returns a 1x1 white texture on failure
GLuint whiteTexture();
