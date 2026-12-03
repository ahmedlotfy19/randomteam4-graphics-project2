#include "hud.h"
#include <cstdint>
#include <cstring>

bool Hud::init(const std::string& shaderDir, std::string& err) {
    if (!shader.load(shaderDir + "hud.vert", shaderDir + "hud.frag", err)) return false;

    // --- build a 16x6 glyph atlas (ASCII 32..127) with GDI
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = ATLAS_W;
    bi.bmiHeader.biHeight = -ATLAS_H;   // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    HFONT font = CreateFontA(-28, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    HGDIOBJ oldFont = SelectObject(dc, font);
    memset(bits, 0, ATLAS_W * ATLAS_H * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SIZE sz; GetTextExtentPoint32A(dc, "M", 1, &sz);
    advance = (float)sz.cx;
    for (int c = 32; c < 128; c++) {
        int i = c - 32, col = i % 16, row = i / 16;
        char ch = (char)c;
        TextOutA(dc, (int)(col * cellW) + 2, (int)(row * cellH) + 2, &ch, 1);
    }
    GdiFlush();
    std::vector<uint8_t> alpha(ATLAS_W * ATLAS_H);
    const uint8_t* px = (const uint8_t*)bits;
    for (int i = 0; i < ATLAS_W * ATLAS_H; i++) alpha[i] = px[i * 4 + 1];
    SelectObject(dc, oldFont); SelectObject(dc, oldBmp);
    DeleteObject(font); DeleteObject(bmp); DeleteDC(dc);

    glGenTextures(1, &fontTex);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, alpha.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(4 * sizeof(float)));
    glBindVertexArray(0);
    return true;
}

void Hud::begin(int w, int h) { width = w; height = h; verts.clear(); }

void Hud::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, vec3 c, float a) {
    float q[6][8] = {{x0, y0, u0, v0, c.x, c.y, c.z, a}, {x1, y0, u1, v0, c.x, c.y, c.z, a}, {x1, y1, u1, v1, c.x, c.y, c.z, a},
                     {x0, y0, u0, v0, c.x, c.y, c.z, a}, {x1, y1, u1, v1, c.x, c.y, c.z, a}, {x0, y1, u0, v1, c.x, c.y, c.z, a}};
    verts.insert(verts.end(), &q[0][0], &q[0][0] + 48);
}

void Hud::rect(Rect r, vec3 c, float a) { quad(r.x, r.y, r.x + r.w, r.y + r.h, -1, -1, -1, -1, c, a); }

void Hud::frame(Rect r, vec3 c, float a, float t) {
    rect({r.x, r.y, r.w, t}, c, a);
    rect({r.x, r.y + r.h - t, r.w, t}, c, a);
    rect({r.x, r.y + t, t, r.h - 2 * t}, c, a);
    rect({r.x + r.w - t, r.y + t, t, r.h - 2 * t}, c, a);
}

float Hud::textWidth(const std::string& s, float size) const { return s.size() * advance * (size / cellH); }

void Hud::text(float x, float y, const std::string& s, float size, vec3 c, float a) {
    float k = size / cellH;
    for (unsigned char ch : s) {
        if (ch >= 32 && ch < 128 && ch != ' ') {
            int i = ch - 32, col = i % 16, row = i / 16;
            float u0 = col * cellW / ATLAS_W, v0 = row * cellH / ATLAS_H;
            float u1 = (col + 1) * cellW / ATLAS_W, v1 = (row + 1) * cellH / ATLAS_H;
            // drop shadow, then the glyph
            quad(x + 2, y + 2, x + 2 + cellW * k, y + 2 + cellH * k, u0, v0, u1, v1, vec3(0, 0, 0), a * 0.8f);
            quad(x, y, x + cellW * k, y + cellH * k, u0, v0, u1, v1, c, a);
        }
        x += advance * k;
    }
}

void Hud::end() {
    if (verts.empty()) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader.use();
    shader.set("uProj", ortho(0, (float)width, (float)height, 0, -1, 1));
    shader.set("uFont", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts.size() / 8));
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}
