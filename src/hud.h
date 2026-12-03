// 2D overlay: coloured rectangles + text from a font atlas rendered with Windows GDI
#pragma once
#include "shader.h"
#include <string>
#include <vector>

struct Rect { float x, y, w, h; bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };

class Hud {
public:
    bool init(const std::string& shaderDir, std::string& err);
    void begin(int width, int height);
    void rect(Rect r, vec3 color, float alpha);
    void frame(Rect r, vec3 color, float alpha, float thickness);
    void text(float x, float y, const std::string& s, float size, vec3 color, float alpha = 1.0f);
    float textWidth(const std::string& s, float size) const;
    void end();

private:
    Shader shader;
    GLuint vao = 0, vbo = 0, fontTex = 0;
    std::vector<float> verts;   // x y u v r g b a
    int width = 1, height = 1;
    float advance = 16, cellW = 24, cellH = 36;
    static const int ATLAS_W = 512, ATLAS_H = 256;
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, vec3 c, float a);
};
