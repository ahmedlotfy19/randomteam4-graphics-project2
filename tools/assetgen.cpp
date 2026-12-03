// =====================================================================================
//  assetgen.cpp  -  Procedural asset generator for "Derelict Station" (DMET 502 Project 2)
//
//  Writes every external asset the game loads at runtime:
//     assets/models/*.obj + *.mtl   (Wavefront OBJ meshes with materials)
//     assets/textures/*.bmp         (24-bit textures, tileable where needed)
//     assets/sounds/*.wav           (16-bit mono PCM sound effects / loops)
//
//  Build & run from the project root:   tools\gen_assets.bat
// =====================================================================================
#define _CRT_SECURE_NO_WARNINGS
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <direct.h>

static const float PI = 3.14159265358979f;
static const float D2R = PI / 180.0f;
static std::string OUT = "assets";

// ------------------------------------------------------------------ vector math
struct V3 { float x = 0, y = 0, z = 0; V3() {} V3(float a) : x(a), y(a), z(a) {} V3(float a, float b, float c) : x(a), y(b), z(c) {} };
static V3 operator+(V3 a, V3 b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 operator-(V3 a, V3 b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 operator*(V3 a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
static V3 operator*(float s, V3 a) { return a * s; }
static V3 operator*(V3 a, V3 b) { return V3(a.x * b.x, a.y * b.y, a.z * b.z); }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float len(V3 a) { return std::sqrt(dot(a, a)); }
static V3 norm(V3 a) { float l = len(a); return l > 1e-9f ? a * (1.0f / l) : V3(0, 1, 0); }
static V3 mixc(V3 a, V3 b, float t) { return a + (b - a) * t; }
static float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
static float smooth(float e0, float e1, float x) { float t = clamp01((x - e0) / (e1 - e0)); return t * t * (3 - 2 * t); }
static float fract(float v) { return v - std::floor(v); }

struct M3 {
    V3 c0{1, 0, 0}, c1{0, 1, 0}, c2{0, 0, 1};
    V3 mul(V3 v) const { return c0 * v.x + c1 * v.y + c2 * v.z; }
};
static M3 mmul(const M3& a, const M3& b) { M3 r; r.c0 = a.mul(b.c0); r.c1 = a.mul(b.c1); r.c2 = a.mul(b.c2); return r; }
static M3 rotX(float d) { float c = std::cos(d * D2R), s = std::sin(d * D2R); M3 m; m.c0 = {1, 0, 0}; m.c1 = {0, c, s}; m.c2 = {0, -s, c}; return m; }
static M3 rotY(float d) { float c = std::cos(d * D2R), s = std::sin(d * D2R); M3 m; m.c0 = {c, 0, -s}; m.c1 = {0, 1, 0}; m.c2 = {s, 0, c}; return m; }
static M3 rotZ(float d) { float c = std::cos(d * D2R), s = std::sin(d * D2R); M3 m; m.c0 = {c, s, 0}; m.c1 = {-s, c, 0}; m.c2 = {0, 0, 1}; return m; }

// ------------------------------------------------------------------ noise
static float hashf(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ (uint32_t)(s + 1) * 0xcb1ab31fu;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; h *= 0x27d4eb2du; h ^= h >> 16;
    return (h & 0xFFFFFF) / 16777215.0f;
}
// tileable value noise: x in [0,px), y in [0,py)
static float vnoise2(float x, float y, int px, int py, int s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    auto H = [&](int a, int b) { return hashf(((a % px) + px) % px, ((b % py) + py) % py, s); };
    float a = H(xi, yi), b = H(xi + 1, yi), c = H(xi, yi + 1), d = H(xi + 1, yi + 1);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
// fractal noise over u,v in [0,1) (tileable)
static float fbm(float u, float v, int freq, int oct, int s) {
    float sum = 0, amp = 0.5f, nrm = 0; int f = freq;
    for (int i = 0; i < oct; i++) { sum += amp * vnoise2(u * f, v * f, f, f, s + i * 17); nrm += amp; amp *= 0.5f; f *= 2; }
    return sum / nrm;
}

// ------------------------------------------------------------------ images
struct Image {
    int w, h; std::vector<V3> px;
    Image(int W, int H) : w(W), h(H), px((size_t)W * H) {}
};
template <class F> static Image gen(int W, int H, F f) {
    Image im(W, H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) im.px[(size_t)y * W + x] = f((x + 0.5f) / W, (y + 0.5f) / H, x, y);
    return im;
}
// rows are written bottom-up, so image row y=0 maps to texture v=0 (OBJ convention)
static void saveBMP(const std::string& name, const Image& im) {
    std::string path = OUT + "/textures/" + name + ".bmp";
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { printf("cannot write %s\n", path.c_str()); return; }
    int row = (im.w * 3 + 3) & ~3, size = 54 + row * im.h;
    uint8_t hd[54] = {'B', 'M'};
    auto w32 = [&](int o, uint32_t v) { memcpy(hd + o, &v, 4); };
    auto w16 = [&](int o, uint16_t v) { memcpy(hd + o, &v, 2); };
    w32(2, size); w32(10, 54); w32(14, 40); w32(18, im.w); w32(22, im.h); w16(26, 1); w16(28, 24); w32(34, row * im.h);
    w32(38, 2835); w32(42, 2835);
    fwrite(hd, 1, 54, f);
    std::vector<uint8_t> buf(row, 0);
    for (int y = 0; y < im.h; y++) {
        for (int x = 0; x < im.w; x++) {
            V3 c = im.px[(size_t)y * im.w + x];
            buf[x * 3 + 0] = (uint8_t)(clamp01(c.z) * 255 + 0.5f);
            buf[x * 3 + 1] = (uint8_t)(clamp01(c.y) * 255 + 0.5f);
            buf[x * 3 + 2] = (uint8_t)(clamp01(c.x) * 255 + 0.5f);
        }
        fwrite(buf.data(), 1, row, f);
    }
    fclose(f);
    printf("  texture  %s\n", path.c_str());
}

static V3 C(float r, float g, float b) { return V3(r, g, b); }

// ------------------------------------------------------------------ textures
static Image tWallPanel() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.50f, 0.53f, 0.57f) * (0.82f + 0.3f * fbm(u, v, 8, 4, 11));
        int px = x % 128, py = y % 128;
        int e = std::min(std::min(px, 127 - px), std::min(py, 127 - py));
        if (py >= 50 && py < 78) { c = mixc(c, C(0.16f, 0.2f, 0.26f), 0.85f); if (py == 50 || py == 77) c = c * 1.7f; }
        if (py >= 92 && py < 112 && px >= 24 && px < 104 && (px / 4) % 2 == 0) c = c * 0.35f;
        c = c * (0.86f + 0.14f * vnoise2(u * 16, v * 2, 16, 2, 7));
        c = c * (0.7f + 0.3f * smooth(0, 48, (float)py));
        if (e < 2) c = c * 0.28f; else if (e < 4) c = c * 1.2f;
        const int cs[2] = {10, 117};
        for (int a : cs) for (int b : cs) { float d = std::hypot((float)(px - a), (float)(py - b)); if (d < 3.5f) c = C(0.72f, 0.74f, 0.77f) * (1.2f - d * 0.15f); }
        return c;
    });
}
static Image tFloorPlate() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.30f, 0.31f, 0.33f) * (0.75f + 0.45f * fbm(u, v, 8, 4, 21));
        int cx = (x % 16) - 8, cy = (y % 16) - 8;
        float a = (cx + cy) * 0.707f, b = (cx - cy) * 0.707f;
        if (((x / 16) + (y / 16)) % 2) std::swap(a, b);
        if (std::fabs(a) < 5.0f && std::fabs(b) < 1.5f) c = c * (b > 0 ? 1.45f : 1.2f);
        int px = x % 128, py = y % 128;
        int e = std::min(std::min(px, 127 - px), std::min(py, 127 - py));
        if (e < 2) c = c * 0.3f;
        float wear = fbm(u, v, 4, 3, 99);
        if (wear > 0.6f) c = mixc(c, C(0.45f, 0.44f, 0.42f), (wear - 0.6f) * 2.0f);
        return c;
    });
}
static Image tReactorFloor() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.24f, 0.24f, 0.23f) * (0.75f + 0.45f * fbm(u, v, 8, 4, 31));
        int px = x % 64, py = y % 64;
        int e = std::min(std::min(px, 63 - px), std::min(py, 63 - py));
        float dx = (float)((x % 16) - 8), dy = (float)((y % 16) - 8);
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < 3.0f) c = c * (dy > 0 ? 1.35f : 1.1f);
        if (e < 2) c = c * 0.25f;
        float rust = fbm(u, v, 4, 4, 77);
        if (rust > 0.55f) c = mixc(c, C(0.33f, 0.18f, 0.09f), (rust - 0.55f) * 1.8f);
        return c;
    });
}
static Image tCeiling() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.20f, 0.21f, 0.23f) * (0.8f + 0.35f * fbm(u, v, 8, 3, 41));
        int px = x % 64, py = y % 64;
        int e = std::min(std::min(px, 63 - px), std::min(py, 63 - py));
        if (e < 2) c = c * 0.3f;
        if (((x / 64) + (y / 64)) % 3 == 0 && px > 12 && px < 52 && py > 16 && py < 48 && (py / 3) % 2 == 0) c = c * 0.25f;
        return c;
    });
}
static Image tBrushed(V3 base, int seed) {
    return gen(256, 256, [=](float u, float v, int, int) {
        float s = vnoise2(u * 4, v * 128, 4, 128, seed) * 0.6f + vnoise2(u * 16, v * 256, 16, 256, seed + 1) * 0.4f;
        V3 c = base * (0.78f + 0.35f * s) * (0.85f + 0.25f * fbm(u, v, 4, 3, seed + 5));
        return c;
    });
}
static Image tHazard() {
    return gen(256, 256, [](float u, float v, int, int) {
        bool yel = fract((u + v) * 4.0f) < 0.5f;
        V3 c = yel ? C(0.92f, 0.68f, 0.08f) : C(0.07f, 0.07f, 0.07f);
        float w = fbm(u, v, 8, 4, 51);
        if (w > 0.6f) c = mixc(c, C(0.4f, 0.4f, 0.42f), clamp01((w - 0.6f) * 3.0f));
        return c * (0.85f + 0.2f * fbm(u, v, 16, 2, 52));
    });
}
static Image tScreen(bool alarm) {
    V3 bg = alarm ? C(0.08f, 0.01f, 0.01f) : C(0.01f, 0.05f, 0.045f);
    V3 fg = alarm ? C(1.0f, 0.25f, 0.12f) : C(0.25f, 1.0f, 0.65f);
    V3 fg2 = alarm ? C(1.0f, 0.75f, 0.2f) : C(0.3f, 0.75f, 1.0f);
    return gen(256, 256, [=](float u, float v, int x, int y) {
        V3 c = bg;
        int row = (255 - y) / 12, ry = (255 - y) % 12;
        // text lines (upper half)
        if (row >= 1 && row < 10 && ry >= 3 && ry < 9 && x > 14) {
            float lenRow = 60 + 170 * hashf(row, 3, alarm ? 9 : 4);
            int cell = (x - 14) / 7;
            if (x < lenRow && (x - 14) % 7 < 5 && hashf(cell, row, 5) > 0.25f) c = (row == 1 ? fg2 : fg) * (0.75f + 0.25f * hashf(cell, row, 6));
        }
        // graph (lower half)
        if (y < 110 && y > 12 && x > 14 && x < 242) {
            float g = 60 + 30 * std::sin(u * 18.0f) * std::sin(u * 5.0f + 1.0f) + 10 * std::sin(u * 61.0f);
            if (alarm) g = 60 + 40 * (fract(u * 6) < 0.5f ? 1.0f : -1.0f) * std::sin(u * 40);
            if (std::fabs(y - g) < 2.0f) c = fg2;
            if (x % 32 == 0 || y % 24 == 0) c = c + fg * 0.12f;
        }
        if (alarm && y > 150 && y < 175 && x > 40 && x < 216 && fract(u * 3) < 0.5f) c = fg;
        int e = std::min(std::min(x, 255 - x), std::min(y, 255 - y));
        if (e < 5) c = fg * 0.35f;
        if (y % 2) c = c * 0.8f;
        return c;
    });
}
static Image tGlass() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = mixc(C(0.04f, 0.32f, 0.42f), C(0.25f, 0.85f, 0.9f), v * 0.9f) * (0.85f + 0.3f * fbm(u, v, 4, 4, 61));
        // bubbles
        for (int i = 0; i < 40; i++) {
            float bx = hashf(i, 1, 62), by = fract(hashf(i, 2, 62) + 0.0f), br = 0.006f + 0.012f * hashf(i, 3, 62);
            float dx = (u - bx) * 3.14f, dy = (v - by) * 1.6f;
            float d = std::sqrt(dx * dx + dy * dy);
            if (d < br) c = mixc(c, C(0.85f, 1.0f, 1.0f), 0.6f * (d / br));
        }
        // dark humanoid specimen floating inside (front of the tube is u = 0.5)
        float X = (u - 0.5f) * 3.14f, Y = v * 1.6f;
        float s = 0;
        float hx = X / 0.1f, hy = (Y - 1.36f) / 0.12f; if (hx * hx + hy * hy < 1) s = 1;
        if (std::fabs(X) < 0.16f && Y > 0.78f && Y < 1.25f) s = 1;
        if (Y > 0.12f && Y < 0.8f && std::fabs(std::fabs(X) - 0.07f - (0.8f - Y) * 0.03f) < 0.055f) s = 1;
        if (Y > 0.62f && Y < 1.22f && std::fabs(std::fabs(X) - 0.21f - (1.22f - Y) * 0.12f) < 0.04f) s = 1;
        if (s > 0) c = mixc(c, C(0.02f, 0.1f, 0.12f), 0.85f);
        return c;
    });
}
static Image tRust() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        float n = fbm(u, v, 4, 5, 71);
        V3 c = mixc(C(0.36f, 0.32f, 0.29f), C(0.45f, 0.2f, 0.08f), smooth(0.4f, 0.7f, n));
        c = c * (0.75f + 0.4f * fbm(u, v, 32, 2, 72));
        if (hashf(x, y, 73) > 0.985f) c = c * 0.4f;
        return c;
    });
}
static Image tCopper() {
    return gen(256, 256, [](float u, float v, int, int) {
        V3 c = C(0.72f, 0.42f, 0.24f) * (0.8f + 0.3f * vnoise2(u * 4, v * 128, 4, 128, 81));
        float o = fbm(u, v, 4, 4, 82);
        if (o > 0.6f) c = mixc(c, C(0.28f, 0.52f, 0.42f), clamp01((o - 0.6f) * 3.0f));
        return c;
    });
}
static Image tSuit() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.86f, 0.85f, 0.81f) * (0.9f + 0.12f * fbm(u, v, 8, 4, 91));
        c = c * (((x + y) % 2) ? 0.97f : 1.03f);
        if (y % 32 < 2) c = c * 0.75f;
        if (x % 64 < 1) c = c * 0.85f;
        float d = fbm(u, v, 4, 4, 92);
        if (d > 0.62f) c = mixc(c, C(0.45f, 0.42f, 0.38f), (d - 0.62f) * 2.0f);
        return c;
    });
}
static Image tVisor() {
    return gen(256, 256, [](float u, float v, int, int) {
        V3 c = mixc(C(0.18f, 0.1f, 0.03f), C(0.95f, 0.72f, 0.3f), std::pow(v, 1.4f));
        float band = std::fabs((u * 0.6f + v) - 1.05f);
        if (band < 0.05f) c = mixc(c, C(1, 0.95f, 0.85f), (0.05f - band) * 14.0f);
        return c;
    });
}
static Image tCrate() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.82f, 0.38f, 0.09f) * (0.85f + 0.25f * fbm(u, v, 8, 4, 101));
        int e = std::min(std::min(x, 255 - x), std::min(y, 255 - y));
        if (e < 22) c = c * 0.68f;
        if (e < 3) c = c * 0.5f;
        if (e >= 22 && (x % 40) < 3) c = c * 0.8f;
        float dx = std::fabs(x - 128.0f), dy = std::fabs(y - 128.0f);
        if ((dx < 18 && dy < 52) || (dy < 18 && dx < 52)) c = C(0.92f, 0.9f, 0.86f) * (0.85f + 0.2f * fbm(u, v, 8, 2, 102));
        float s = fbm(u, v, 16, 2, 103);
        if (s > 0.68f) c = mixc(c, C(0.3f, 0.3f, 0.3f), 0.6f);
        return c;
    });
}
static Image tFabric() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        float w = std::sin(x * PI / 2) * std::sin(y * PI / 2);
        return C(0.11f, 0.14f, 0.24f) * (0.9f + 0.15f * w) * (0.85f + 0.3f * fbm(u, v, 8, 3, 111));
    });
}
static Image tRubber() {
    return gen(256, 256, [](float u, float v, int, int) { return C(0.075f, 0.075f, 0.08f) * (0.75f + 0.5f * fbm(u, v, 32, 3, 121)); });
}
static Image tLightPanel() {
    return gen(128, 128, [](float u, float v, int x, int y) {
        V3 c = C(1.0f, 0.97f, 0.9f);
        if (x % 16 == 0 || y % 16 == 0) c = c * 0.82f;
        int e = std::min(std::min(x, 127 - x), std::min(y, 127 - y));
        if (e < 6) c = C(0.25f, 0.26f, 0.28f);
        return c;
    });
}
static Image tServer() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.06f, 0.065f, 0.075f) * (0.85f + 0.3f * fbm(u, v, 8, 3, 131));
        int row = y / 16, ry = y % 16;
        if (ry < 1) return c * 0.4f;
        if (x < 120 && ry > 3 && ry < 13 && x % 6 < 3 && x > 10) c = C(0.015f, 0.015f, 0.02f);
        if (x > 135 && x < 200 && ry > 3 && ry < 13) { c = C(0.14f, 0.15f, 0.17f); if (x % 16 == 0) c = c * 0.4f; }
        for (int k = 0; k < 3; k++) {
            int lx = 212 + k * 12, ly = 8;
            if (std::abs(x - lx) < 3 && std::abs(ry - ly) < 3) {
                float h = hashf(row, k, 132);
                c = h < 0.45f ? C(0.2f, 1.0f, 0.35f) : (h < 0.8f ? C(0.25f, 0.55f, 1.0f) : C(1.0f, 0.6f, 0.1f));
            }
        }
        return c;
    });
}
static Image tEnergy() {
    return gen(256, 256, [](float u, float v, int, int) {
        float f = fbm(u, v, 4, 5, 141);
        float sw = 0.5f + 0.5f * std::sin((u * 6.0f + f * 4.0f) * 2 * PI + std::sin(v * 2 * PI * 2) * 2.0f);
        float t = clamp01(f * 0.8f + sw * 0.5f);
        return mixc(C(0.05f, 0.35f, 0.9f), C(0.8f, 0.97f, 1.0f), t * t);
    });
}
static Image tStarfield() {
    return gen(512, 256, [](float u, float v, int x, int y) {
        V3 c = mixc(C(0.004f, 0.006f, 0.02f), C(0.06f, 0.02f, 0.09f), fbm(u, v, 3, 5, 151) * 1.2f);
        c = c + C(0.0f, 0.04f, 0.07f) * smooth(0.55f, 0.85f, fbm(u, v, 2, 5, 152));
        float h = hashf(x, y, 153);
        if (h > 0.9965f) c = C(1, 1, 1) * (0.5f + 0.5f * hashf(x, y, 154));
        else if (h > 0.993f) c = c + C(0.35f, 0.38f, 0.45f);
        // planet in the lower-left corner with a thin cyan atmosphere
        float X = u * 3.6f, Y = v;
        float d = std::sqrt((X - 0.6f) * (X - 0.6f) + (Y + 1.55f) * (Y + 1.55f));
        if (d < 2.0f) {
            float n = fbm(u * 0.5f, v, 4, 4, 155);
            V3 pl = mixc(C(0.05f, 0.08f, 0.14f), C(0.22f, 0.28f, 0.34f), n);
            pl = pl * (0.35f + 0.65f * smooth(-1.0f, 1.0f, (X - 0.6f) * 0.8f + (Y + 1.55f) * 0.9f));
            c = pl;
        }
        if (d >= 1.98f && d < 2.08f) c = c + C(0.2f, 0.6f, 0.9f) * (1.0f - (d - 1.98f) / 0.1f);
        return c;
    });
}
static Image tReactorWall() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.31f, 0.30f, 0.29f) * (0.78f + 0.35f * fbm(u, v, 8, 4, 161));
        int px = x % 128, py = y % 128;
        int e = std::min(std::min(px, 127 - px), std::min(py, 127 - py));
        float r = fbm(u, v, 4, 4, 162);
        float streak = vnoise2(u * 32, v * 2, 32, 2, 163);
        if (r * 0.6f + streak * 0.5f > 0.62f) c = mixc(c, C(0.38f, 0.17f, 0.07f), 0.7f);
        if (e < 3) c = c * 0.25f; else if (e < 6) c = c * 1.15f;
        if (py > 56 && py < 72) c = c * 0.7f;
        const int cs[3] = {14, 64, 113};
        for (int a : cs) for (int b : {14, 113}) { float d = std::hypot((float)(px - a), (float)(py - b)); if (d < 5) c = C(0.5f, 0.5f, 0.5f) * (1.3f - d * 0.12f); }
        return c;
    });
}
static Image tGrate() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.02f, 0.02f, 0.025f);
        if (x % 16 < 4 || y % 32 < 5) c = C(0.33f, 0.34f, 0.36f) * (0.75f + 0.4f * fbm(u, v, 8, 3, 171));
        return c;
    });
}
static Image tWarningSign() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 yel = C(0.95f, 0.74f, 0.08f), blk = C(0.05f, 0.05f, 0.05f);
        V3 c = yel;
        int e = std::min(std::min(x, 255 - x), std::min(y, 255 - y));
        if (e < 12) c = blk;
        // triangle with exclamation mark, centred at (128,150)
        float tx = x - 128.0f, ty = y - 90.0f;
        bool outer = ty > 0 && ty < 140 && std::fabs(tx) < (140 - ty) * 0.6f;
        bool inner = ty > 14 && ty < 122 && std::fabs(tx) < (122 - ty) * 0.6f - 6;
        if (outer) c = blk;
        if (inner) c = yel;
        if (std::fabs(tx) < 7 && ty > 45 && ty < 98) c = blk;
        if (std::fabs(tx) < 7 && ty > 28 && ty < 40) c = blk;
        // fake text lines
        if (y > 32 && y < 44 && x > 40 && x < 216 && (x / 9) % 4 != 3) c = blk;
        if (y > 54 && y < 64 && x > 60 && x < 196 && (x / 7) % 5 != 4) c = blk;
        float w = fbm(u, v, 8, 4, 181);
        if (w > 0.63f) c = mixc(c, C(0.45f, 0.42f, 0.38f), clamp01((w - 0.63f) * 3));
        return c;
    });
}
static Image tKeyboard() {
    return gen(256, 128, [](float u, float v, int x, int y) {
        V3 c = C(0.05f, 0.05f, 0.06f);
        int kx = x % 20, ky = y % 24;
        if (kx > 2 && kx < 18 && ky > 3 && ky < 21) {
            c = C(0.22f, 0.23f, 0.25f) * (0.9f + 0.2f * fbm(u, v, 8, 2, 191));
            if (kx > 7 && kx < 12 && ky > 9 && ky < 15 && hashf(x / 20, y / 24, 192) > 0.5f) c = C(0.4f, 0.85f, 0.75f);
        }
        return c;
    });
}
static Image tPaint() {
    return gen(256, 256, [](float u, float v, int x, int y) {
        V3 c = C(0.86f, 0.86f, 0.85f) * (0.88f + 0.18f * fbm(u, v, 8, 4, 201));
        float chip = fbm(u, v, 8, 5, 202);
        if (chip > 0.74f) c = C(0.3f, 0.3f, 0.32f) * (0.8f + 0.4f * hashf(x, y, 203));
        float sc = std::fabs(std::sin((u * 7 + v * 3) * 2 * PI * 3 + fbm(u, v, 4, 2, 204) * 6));
        if (sc < 0.015f && fbm(u, v, 4, 2, 205) > 0.55f) c = c * 0.5f;
        return c;
    });
}
static Image tGlow() {
    return gen(128, 128, [](float u, float v, int, int) {
        float r = std::sqrt((u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f));
        return C(1, 1, 1) * (0.88f + 0.12f * std::sin(r * 60.0f));
    });
}

// ------------------------------------------------------------------ materials
struct Mat { std::string tex; V3 Kd{1}, Ks{0.3f}, Ke{0}; float Ns = 32; };
static std::map<std::string, Mat> MATS;
static void defineMaterials() {
    auto M = [](const char* n, const char* tex, V3 Kd, V3 Ks, float Ns, V3 Ke) { MATS[n] = Mat{tex, Kd, Ks, Ke, Ns}; };
    M("wall", "wall_panel", V3(1), V3(0.25f), 32, V3(0));
    M("floor", "floor_plate", V3(1), V3(0.45f), 48, V3(0));
    M("floor2", "reactor_floor", V3(1), V3(0.4f), 40, V3(0));
    M("ceiling", "ceiling", V3(1), V3(0.15f), 16, V3(0));
    M("reactor_wall", "reactor_wall", V3(1), V3(0.25f), 24, V3(0));
    M("metal_dark", "metal_dark", V3(1), V3(0.6f), 64, V3(0));
    M("metal_light", "metal_light", V3(1), V3(0.7f), 80, V3(0));
    M("hazard", "hazard", V3(1), V3(0.3f), 24, V3(0));
    M("screen", "screen", V3(0.4f), V3(0.6f), 96, V3(1.4f));
    M("screen_red", "screen_red", V3(0.4f), V3(0.6f), 96, V3(1.4f));
    M("glass", "glass", V3(0.8f), V3(1.0f), 128, V3(0.75f));
    M("rust", "rust", V3(1), V3(0.15f), 16, V3(0));
    M("copper", "copper", V3(1), V3(0.8f), 64, V3(0));
    M("suit", "suit", V3(1), V3(0.2f), 12, V3(0));
    M("visor", "visor", V3(1), V3(1.2f), 180, V3(0.12f));
    M("crate", "crate", V3(1), V3(0.2f), 20, V3(0));
    M("fabric", "fabric", V3(1), V3(0.05f), 8, V3(0));
    M("rubber", "rubber", V3(1), V3(0.15f), 12, V3(0));
    M("light_panel", "light_panel", V3(1), V3(0), 1, V3(1.6f));
    M("server", "server", V3(1), V3(0.4f), 64, V3(0.9f));
    M("energy", "energy", V3(1), V3(0.5f), 64, V3(1.7f));
    M("starfield", "starfield", V3(0), V3(0), 1, V3(1.0f));
    M("grate", "grate", V3(1), V3(0.5f), 48, V3(0));
    M("warning", "warning_sign", V3(1), V3(0.25f), 24, V3(0));
    M("keyboard", "keyboard", V3(1), V3(0.3f), 32, V3(0.35f));
    M("paint_white", "paint", V3(0.92f, 0.92f, 0.9f), V3(0.35f), 40, V3(0));
    M("paint_blue", "paint", V3(0.3f, 0.47f, 0.75f), V3(0.35f), 40, V3(0));
    M("paint_red", "paint", V3(0.8f, 0.17f, 0.12f), V3(0.35f), 40, V3(0));
    M("paint_green", "paint", V3(0.3f, 0.55f, 0.35f), V3(0.35f), 40, V3(0));
    M("paint_yellow", "paint", V3(0.95f, 0.72f, 0.12f), V3(0.35f), 40, V3(0));
    M("lamp_point", "glow", V3(1), V3(0.5f), 64, V3(1.0f));   // emission follows the scene's point light
    M("lamp_spot", "glow", V3(1), V3(0.5f), 64, V3(1.0f));    // emission follows the scene's spotlight
    M("led_red", "glow", V3(1, 0.2f, 0.15f), V3(0.5f), 64, V3(1.6f, 0.25f, 0.15f));
    M("led_green", "glow", V3(0.2f, 1, 0.35f), V3(0.5f), 64, V3(0.25f, 1.5f, 0.4f));
}

// ------------------------------------------------------------------ mesh builder
struct Vtx { V3 p, n; float u = 0, v = 0; };
struct Mesh {
    std::vector<std::string> order;
    std::map<std::string, std::vector<Vtx>> tris;
    M3 R; V3 O;
    void frame(V3 o, M3 r = M3()) { O = o; R = r; }
    void reset() { O = V3(); R = M3(); }
    void tri(const std::string& m, Vtx a, Vtx b, Vtx c) {
        a.p = O + R.mul(a.p); b.p = O + R.mul(b.p); c.p = O + R.mul(c.p);
        a.n = norm(R.mul(a.n)); b.n = norm(R.mul(b.n)); c.n = norm(R.mul(c.n));
        V3 fn = cross(b.p - a.p, c.p - a.p);
        if (len(fn) < 1e-10f) return;
        if (dot(fn, a.n + b.n + c.n) < 0) std::swap(b, c);   // enforce CCW winding facing the normal
        if (!tris.count(m)) order.push_back(m);
        auto& t = tris[m]; t.push_back(a); t.push_back(b); t.push_back(c);
    }
    void quad(const std::string& m, Vtx a, Vtx b, Vtx c, Vtx d) { tri(m, a, b, c); tri(m, a, c, d); }
};
static Vtx VX(V3 p, V3 n, float u, float v) { Vtx t; t.p = p; t.n = n; t.u = u; t.v = v; return t; }

// flat rectangle: centre c, half-extent vectors T (u direction) and B (v direction), normal n.
// uvs > 0 : texture repeats every 1/uvs metres (world projected, seams line up); uvs <= 0 : fit 0..1
static void panel(Mesh& m, const std::string& mat, V3 c, V3 T, V3 B, V3 n, float uvs) {
    V3 p[4] = {c - T - B, c + T - B, c + T + B, c - T + B};
    float st[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    V3 tu = norm(T), bu = norm(B);
    Vtx v[4];
    for (int i = 0; i < 4; i++) {
        float u = uvs > 0 ? dot(p[i], tu) * uvs : st[i][0];
        float w = uvs > 0 ? dot(p[i], bu) * uvs : st[i][1];
        v[i] = VX(p[i], n, u, w);
    }
    m.quad(mat, v[0], v[1], v[2], v[3]);
}
static void box(Mesh& m, const std::string& mat, V3 c, V3 s, float uvs = 1.0f, const std::string& front = "") {
    V3 h = s * 0.5f;
    panel(m, mat, c + V3(h.x, 0, 0), V3(0, 0, -h.z), V3(0, h.y, 0), V3(1, 0, 0), uvs);
    panel(m, mat, c - V3(h.x, 0, 0), V3(0, 0, h.z), V3(0, h.y, 0), V3(-1, 0, 0), uvs);
    panel(m, front.empty() ? mat : front, c + V3(0, 0, h.z), V3(h.x, 0, 0), V3(0, h.y, 0), V3(0, 0, 1), front.empty() ? uvs : 0.0f);
    panel(m, mat, c - V3(0, 0, h.z), V3(-h.x, 0, 0), V3(0, h.y, 0), V3(0, 0, -1), uvs);
    panel(m, mat, c + V3(0, h.y, 0), V3(h.x, 0, 0), V3(0, 0, -h.z), V3(0, 1, 0), uvs);
    panel(m, mat, c - V3(0, h.y, 0), V3(h.x, 0, 0), V3(0, 0, h.z), V3(0, -1, 0), uvs);
}
// cylinder / frustum from a to b. uvs > 0 world tiling, uvs <= 0 fit. u = 0.5 faces local +Z for vertical cylinders
static void cyl(Mesh& m, const std::string& mat, V3 a, V3 b, float r0, float r1, int seg, bool capA, bool capB, float uvs = 1.0f) {
    V3 d = b - a; float L = len(d); V3 dn = norm(d);
    V3 u, w;
    if (std::fabs(dn.y) > 0.99f) { u = V3(1, 0, 0); w = V3(0, 0, dn.y > 0 ? 1.f : -1.f); }
    else { V3 ref = V3(0, 1, 0); u = norm(cross(ref, dn)); w = cross(dn, u); }
    float circ = PI * (r0 + r1);
    for (int i = 0; i < seg; i++) {
        float a0 = (float)i / seg * 2 * PI, a1 = (float)(i + 1) / seg * 2 * PI;
        V3 rd0 = u * std::cos(a0) + w * std::sin(a0), rd1 = u * std::cos(a1) + w * std::sin(a1);
        V3 n0 = norm(rd0 * L + dn * (r0 - r1)), n1 = norm(rd1 * L + dn * (r0 - r1));
        float us = uvs > 0 ? circ * uvs : 1.0f, vs = uvs > 0 ? L * uvs : 1.0f;
        float u0 = ((float)i / seg + 0.75f) * us, u1 = ((float)(i + 1) / seg + 0.75f) * us;
        m.quad(mat, VX(a + rd0 * r0, n0, u0, 0), VX(a + rd1 * r0, n1, u1, 0), VX(b + rd1 * r1, n1, u1, vs), VX(b + rd0 * r1, n0, u0, vs));
        if (capA && r0 > 0) m.tri(mat, VX(a, dn * -1, 0.5f, 0.5f), VX(a + rd0 * r0, dn * -1, 0.5f + 0.5f * std::cos(a0), 0.5f + 0.5f * std::sin(a0)), VX(a + rd1 * r0, dn * -1, 0.5f + 0.5f * std::cos(a1), 0.5f + 0.5f * std::sin(a1)));
        if (capB && r1 > 0) m.tri(mat, VX(b, dn, 0.5f, 0.5f), VX(b + rd0 * r1, dn, 0.5f + 0.5f * std::cos(a0), 0.5f + 0.5f * std::sin(a0)), VX(b + rd1 * r1, dn, 0.5f + 0.5f * std::cos(a1), 0.5f + 0.5f * std::sin(a1)));
    }
}
// (partial) ellipsoid. lat in [-90,90], lon in [-180,180], lon 0 faces +Z
static void sphere(Mesh& m, const std::string& mat, V3 c, V3 r, int seg, int rings, float lat0 = -90, float lat1 = 90, float lon0 = -180, float lon1 = 180) {
    auto P = [&](int i, int j) {
        float lon = (lon0 + (lon1 - lon0) * i / seg) * D2R, lat = (lat0 + (lat1 - lat0) * j / rings) * D2R;
        V3 d(std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon));
        return VX(c + d * r, norm(V3(d.x / r.x, d.y / r.y, d.z / r.z)), (float)i / seg, (float)j / rings);
    };
    for (int i = 0; i < seg; i++)
        for (int j = 0; j < rings; j++) m.quad(mat, P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1));
}
// torus around local Y axis, oriented by o
static void torus(Mesh& m, const std::string& mat, V3 c, float R, float r, int seg, int sides, M3 o = M3()) {
    auto P = [&](int i, int j) {
        float th = (float)i / seg * 2 * PI, ph = (float)j / sides * 2 * PI;
        V3 n(std::cos(ph) * std::cos(th), std::sin(ph), std::cos(ph) * std::sin(th));
        V3 p((R + r * std::cos(ph)) * std::cos(th), r * std::sin(ph), (R + r * std::cos(ph)) * std::sin(th));
        return VX(c + o.mul(p), o.mul(n), (float)i / seg * 8.0f, (float)j / sides);
    };
    for (int i = 0; i < seg; i++)
        for (int j = 0; j < sides; j++) m.quad(mat, P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1));
}
// flat ring on the floor (normal +Y)
static void annulus(Mesh& m, const std::string& mat, V3 c, float r0, float r1, int seg, float uvs) {
    for (int i = 0; i < seg; i++) {
        float a0 = (float)i / seg * 2 * PI, a1 = (float)(i + 1) / seg * 2 * PI;
        V3 p[4] = {c + V3(std::cos(a0) * r0, 0, std::sin(a0) * r0), c + V3(std::cos(a1) * r0, 0, std::sin(a1) * r0),
                   c + V3(std::cos(a1) * r1, 0, std::sin(a1) * r1), c + V3(std::cos(a0) * r1, 0, std::sin(a0) * r1)};
        Vtx v[4];
        for (int k = 0; k < 4; k++) v[k] = VX(p[k], V3(0, 1, 0), p[k].x * uvs, p[k].z * uvs);
        m.quad(mat, v[0], v[1], v[2], v[3]);
    }
}
// wall rectangles on axis-aligned planes
static void wallZ(Mesh& m, const std::string& mat, float z, float x0, float x1, float y0, float y1, float nz, float uvs) {
    panel(m, mat, V3((x0 + x1) / 2, (y0 + y1) / 2, z), V3((x1 - x0) / 2, 0, 0), V3(0, (y1 - y0) / 2, 0), V3(0, 0, nz), uvs);
}
static void wallX(Mesh& m, const std::string& mat, float x, float z0, float z1, float y0, float y1, float nx, float uvs) {
    panel(m, mat, V3(x, (y0 + y1) / 2, (z0 + z1) / 2), V3(0, 0, (z1 - z0) / 2), V3(0, (y1 - y0) / 2, 0), V3(nx, 0, 0), uvs);
}
static void floorRect(Mesh& m, const std::string& mat, float y, float x0, float x1, float z0, float z1, float ny, float uvs) {
    panel(m, mat, V3((x0 + x1) / 2, y, (z0 + z1) / 2), V3((x1 - x0) / 2, 0, 0), V3(0, 0, (z1 - z0) / 2), V3(0, ny, 0), uvs);
}

static void writeModel(const std::string& name, Mesh& m) {
    std::string base = OUT + "/models/" + name;
    FILE* f = fopen((base + ".obj").c_str(), "w");
    if (!f) { printf("cannot write %s.obj\n", base.c_str()); return; }
    fprintf(f, "# %s.obj - generated by tools/assetgen.cpp\nmtllib %s.mtl\no %s\n", name.c_str(), name.c_str(), name.c_str());
    int next = 1; size_t tris = 0;
    for (auto& mat : m.order) {
        auto& t = m.tris[mat];
        std::map<std::string, int> idx;
        std::vector<int> ids;
        std::string vbuf, tbuf, nbuf;
        char line[160];
        for (auto& v : t) {
            char key[160];
            snprintf(key, sizeof key, "%.4f %.4f %.4f|%.3f %.3f %.3f|%.4f %.4f", v.p.x, v.p.y, v.p.z, v.n.x, v.n.y, v.n.z, v.u, v.v);
            auto it = idx.find(key);
            if (it != idx.end()) { ids.push_back(it->second); continue; }
            int id = next++; idx[key] = id; ids.push_back(id);
            snprintf(line, sizeof line, "v %.4f %.4f %.4f\n", v.p.x, v.p.y, v.p.z); vbuf += line;
            snprintf(line, sizeof line, "vt %.4f %.4f\n", v.u, v.v); tbuf += line;
            snprintf(line, sizeof line, "vn %.3f %.3f %.3f\n", v.n.x, v.n.y, v.n.z); nbuf += line;
        }
        fputs(vbuf.c_str(), f); fputs(tbuf.c_str(), f); fputs(nbuf.c_str(), f);
        fprintf(f, "g %s_%s\nusemtl %s\n", name.c_str(), mat.c_str(), mat.c_str());
        for (size_t i = 0; i + 2 < ids.size(); i += 3)
            fprintf(f, "f %d/%d/%d %d/%d/%d %d/%d/%d\n", ids[i], ids[i], ids[i], ids[i + 1], ids[i + 1], ids[i + 1], ids[i + 2], ids[i + 2], ids[i + 2]);
        tris += t.size() / 3;
    }
    fclose(f);
    FILE* g = fopen((base + ".mtl").c_str(), "w");
    fprintf(g, "# %s.mtl - generated by tools/assetgen.cpp\n", name.c_str());
    for (auto& mat : m.order) {
        Mat& d = MATS[mat];
        fprintf(g, "\nnewmtl %s\nKa 0 0 0\nKd %.3f %.3f %.3f\nKs %.3f %.3f %.3f\nNs %.1f\nKe %.3f %.3f %.3f\nillum 2\nmap_Kd ../textures/%s.bmp\n",
                mat.c_str(), d.Kd.x, d.Kd.y, d.Kd.z, d.Ks.x, d.Ks.y, d.Ks.z, d.Ns, d.Ke.x, d.Ke.y, d.Ke.z, d.tex.c_str());
    }
    fclose(g);
    printf("  model    %-18s %6zu triangles\n", name.c_str(), tris);
}

// =====================================================================================
//  MODELS  (local space: +Y up, front faces +Z, origin at the bottom centre unless noted)
// =====================================================================================

// ---------------------------------------------------------------- player
static void mAstronaut(Mesh& m) {
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = 0.12f * sd;
        box(m, "rubber", V3(x, 0.065f, 0.03f), V3(0.15f, 0.13f, 0.29f), 2);
        cyl(m, "suit", V3(x, 0.12f, 0), V3(x, 0.5f, 0.01f), 0.085f, 0.08f, 14, false, false, 2);
        box(m, "metal_light", V3(x, 0.5f, 0.075f), V3(0.12f, 0.1f, 0.05f), 3);
        cyl(m, "suit", V3(x, 0.5f, 0.01f), V3(x * 1.05f, 0.9f, 0), 0.08f, 0.1f, 14, false, false, 2);
        // arms
        float ax = 0.27f * sd;
        sphere(m, "suit", V3(ax, 1.36f, 0), V3(0.1f), 12, 8);
        cyl(m, "suit", V3(ax, 1.36f, 0), V3(ax * 1.16f, 1.06f, 0.03f), 0.075f, 0.07f, 12, false, false, 2);
        sphere(m, "suit", V3(ax * 1.16f, 1.06f, 0.03f), V3(0.07f), 10, 6);
        cyl(m, "suit", V3(ax * 1.16f, 1.06f, 0.03f), V3(ax * 1.24f, 0.82f, 0.12f), 0.068f, 0.06f, 12, false, false, 2);
        torus(m, "metal_light", V3(ax * 1.24f, 0.83f, 0.115f), 0.06f, 0.015f, 12, 6, rotX(-20));
        sphere(m, "rubber", V3(ax * 1.25f, 0.76f, 0.14f), V3(0.055f, 0.075f, 0.06f), 10, 8);
    }
    sphere(m, "suit", V3(0, 0.9f, 0), V3(0.2f, 0.14f, 0.15f), 16, 10);
    torus(m, "metal_dark", V3(0, 0.95f, 0), 0.2f, 0.035f, 24, 8);
    sphere(m, "suit", V3(0, 1.15f, 0), V3(0.24f, 0.3f, 0.165f), 18, 12);
    box(m, "metal_dark", V3(0, 1.22f, 0.16f), V3(0.24f, 0.15f, 0.05f), 3);
    box(m, "screen", V3(0, 1.22f, 0.187f), V3(0.18f, 0.09f, 0.005f), 0);
    box(m, "hazard", V3(0.25f, 1.38f, 0.0f), V3(0.02f, 0.06f, 0.08f), 0);
    torus(m, "metal_light", V3(0, 1.44f, 0), 0.13f, 0.035f, 24, 8);
    // helmet
    sphere(m, "paint_white", V3(0, 1.62f, 0), V3(0.2f), 24, 16);
    sphere(m, "visor", V3(0, 1.62f, 0.0f), V3(0.207f), 18, 10, -30, 38, -62, 62);
    cyl(m, "metal_dark", V3(0.17f, 1.72f, 0.0f), V3(0.17f, 1.72f, 0.12f), 0.032f, 0.032f, 10, true, false, 4);
    cyl(m, "lamp_spot", V3(0.17f, 1.72f, 0.12f), V3(0.17f, 1.72f, 0.125f), 0.03f, 0.03f, 10, false, true, 0);
    // backpack life support
    box(m, "paint_white", V3(0, 1.17f, -0.25f), V3(0.42f, 0.56f, 0.2f), 2);
    box(m, "metal_dark", V3(0, 0.88f, -0.25f), V3(0.36f, 0.06f, 0.18f), 3);
    for (int sd = -1; sd <= 1; sd += 2) cyl(m, "metal_light", V3(0.1f * sd, 0.94f, -0.37f), V3(0.1f * sd, 1.42f, -0.37f), 0.065f, 0.065f, 14, true, true, 2);
    cyl(m, "rubber", V3(0.19f, 1.3f, -0.18f), V3(0.16f, 1.25f, 0.12f), 0.022f, 0.022f, 8, false, false, 4);
    box(m, "led_green", V3(-0.12f, 1.38f, -0.352f), V3(0.05f, 0.03f, 0.01f), 0);
}

// ---------------------------------------------------------------- scene 1 : research / cryo bay
static void mCryoBay(Mesh& m) {
    const float X = 10, Z = 8, H = 4.5f, wu = 1 / 2.25f;
    floorRect(m, "floor", 0, -X, X, -Z, Z, 1, 0.5f);
    floorRect(m, "ceiling", H, -X, X, -Z, Z, -1, 0.5f);
    // north wall (z=-8) with observation window x[-4,4] y[1.2,3.4]
    wallZ(m, "wall", -Z, -X, -4, 0, H, 1, wu); wallZ(m, "wall", -Z, 4, X, 0, H, 1, wu);
    wallZ(m, "wall", -Z, -4, 4, 0, 1.2f, 1, wu); wallZ(m, "wall", -Z, -4, 4, 3.4f, H, 1, wu);
    floorRect(m, "metal_dark", 1.2f, -4, 4, -Z - 0.35f, -Z, 1, 1);
    floorRect(m, "metal_dark", 3.4f, -4, 4, -Z - 0.35f, -Z, -1, 1);
    wallX(m, "metal_dark", -4, -Z - 0.35f, -Z, 1.2f, 3.4f, 1, 1);
    wallX(m, "metal_dark", 4, -Z - 0.35f, -Z, 1.2f, 3.4f, -1, 1);
    wallZ(m, "starfield", -Z - 0.35f, -4, 4, 1.2f, 3.4f, 1, 0);
    for (float x : {-1.33f, 1.33f}) box(m, "metal_dark", V3(x, 2.3f, -Z - 0.15f), V3(0.12f, 2.2f, 0.12f), 2);
    box(m, "metal_light", V3(0, 1.15f, -Z + 0.08f), V3(8.3f, 0.1f, 0.16f), 1);
    // south & west walls
    wallZ(m, "wall", Z, -X, X, 0, H, -1, wu);
    wallX(m, "wall", -X, -Z, Z, 0, H, 1, wu);
    // east wall (x=10) with hatch opening z[-1,1] y[0,2.6] and a dark corridor behind it
    wallX(m, "wall", X, -Z, -1, 0, H, -1, wu); wallX(m, "wall", X, 1, Z, 0, H, -1, wu);
    wallX(m, "wall", X, -1, 1, 2.6f, H, -1, wu);
    floorRect(m, "floor", 0, X, X + 2.5f, -1, 1, 1, 0.5f);
    floorRect(m, "metal_dark", 2.6f, X, X + 2.5f, -1, 1, -1, 1);
    wallZ(m, "metal_dark", -1, X, X + 2.5f, 0, 2.6f, 1, 1);
    wallZ(m, "metal_dark", 1, X, X + 2.5f, 0, 2.6f, -1, 1);
    wallX(m, "rust", X + 2.5f, -1, 1, 0, 2.6f, -1, 0.5f);
    for (float z : {-1.15f, 1.15f}) box(m, "hazard", V3(X - 0.05f, 1.35f, z), V3(0.1f, 2.7f, 0.3f), 1.5f);
    box(m, "hazard", V3(X - 0.05f, 2.75f, 0), V3(0.1f, 0.3f, 2.6f), 1.5f);
    floorRect(m, "hazard", 0.005f, X - 1.4f, X - 0.1f, -1.2f, 1.2f, 1, 0.8f);
    // ceiling light strips, pipes and trims
    for (float z : {-4.0f, 3.0f}) floorRect(m, "light_panel", H - 0.02f, -6, 6, z - 0.3f, z + 0.3f, -1, 0);
    cyl(m, "copper", V3(-X, H - 0.35f, Z - 0.2f), V3(X, H - 0.35f, Z - 0.2f), 0.09f, 0.09f, 12, false, false, 1);
    cyl(m, "paint_blue", V3(-X, H - 0.6f, Z - 0.2f), V3(X, H - 0.6f, Z - 0.2f), 0.06f, 0.06f, 10, false, false, 1);
    cyl(m, "copper", V3(-X + 0.2f, 0, -Z + 0.6f), V3(-X + 0.2f, H, -Z + 0.6f), 0.08f, 0.08f, 12, false, false, 1);
    for (float x = -X + 2; x < X; x += 4) box(m, "metal_dark", V3(x, H - 0.45f, Z - 0.12f), V3(0.08f, 0.5f, 0.2f), 2);
    for (float x : {-X + 0.04f, X - 0.04f}) box(m, "metal_dark", V3(x, 0.08f, 0), V3(0.08f, 0.16f, 2 * Z), 1);
}
static void mCryoPod(Mesh& m) {
    cyl(m, "metal_dark", V3(0, 0, 0), V3(0, 0.25f, 0), 0.72f, 0.68f, 32, false, true, 1.5f);
    cyl(m, "hazard", V3(0, 0.25f, 0), V3(0, 0.32f, 0), 0.62f, 0.6f, 32, false, true, 2);
    cyl(m, "glass", V3(0, 0.32f, 0), V3(0, 1.95f, 0), 0.5f, 0.5f, 40, false, false, 0);
    for (int i = 0; i < 6; i++) {
        float a = i * 60.0f;
        V3 p(0.53f * std::cos(a * D2R), 1.135f, 0.53f * std::sin(a * D2R));
        m.frame(p, rotY(-a)); box(m, "metal_light", V3(0), V3(0.05f, 1.63f, 0.07f), 2); m.reset();
    }
    torus(m, "metal_light", V3(0, 1.0f, 0), 0.52f, 0.025f, 40, 6);
    cyl(m, "metal_dark", V3(0, 1.95f, 0), V3(0, 2.2f, 0), 0.7f, 0.72f, 32, true, false, 1.5f);
    torus(m, "metal_light", V3(0, 1.95f, 0), 0.62f, 0.05f, 40, 8);
    cyl(m, "metal_light", V3(0, 2.2f, 0), V3(0, 2.38f, 0), 0.72f, 0.35f, 32, false, true, 1.5f);
    box(m, "energy", V3(0, 2.08f, 0.71f), V3(0.32f, 0.05f, 0.03f), 0);
    cyl(m, "rubber", V3(0.25f, 2.3f, -0.2f), V3(0.32f, 2.6f, -0.75f), 0.05f, 0.05f, 8, false, false, 2);
    cyl(m, "rubber", V3(-0.25f, 2.3f, -0.2f), V3(-0.36f, 2.55f, -0.8f), 0.05f, 0.05f, 8, false, false, 2);
    m.frame(V3(0, 0.16f, 0.72f), rotX(-12));
    box(m, "metal_light", V3(0), V3(0.38f, 0.22f, 0.06f), 2);
    box(m, "screen", V3(0, 0, 0.032f), V3(0.3f, 0.14f, 0.005f), 0);
    m.reset();
}
static void mLabConsole(Mesh& m) {
    box(m, "metal_light", V3(0, 0.38f, -0.05f), V3(1.7f, 0.76f, 0.6f), 1.5f);
    box(m, "metal_dark", V3(0, 0.05f, 0.24f), V3(1.66f, 0.1f, 0.04f), 2);
    for (float x : {-0.55f, 0.0f, 0.55f}) box(m, "metal_dark", V3(x, 0.42f, 0.255f), V3(0.5f, 0.5f, 0.01f), 2);
    m.frame(V3(0, 0.82f, 0.05f), rotX(14));
    box(m, "metal_dark", V3(0), V3(1.8f, 0.07f, 0.78f), 2);
    box(m, "keyboard", V3(-0.1f, 0.04f, 0.12f), V3(0.9f, 0.015f, 0.3f), 0);
    box(m, "screen", V3(0.62f, 0.04f, 0.08f), V3(0.42f, 0.01f, 0.3f), 0);
    box(m, "led_green", V3(-0.75f, 0.045f, 0.2f), V3(0.08f, 0.02f, 0.05f), 0);
    box(m, "led_red", V3(-0.75f, 0.045f, 0.05f), V3(0.08f, 0.02f, 0.05f), 0);
    m.reset();
    for (int i = -1; i <= 1; i++) {
        float x = i * 0.62f, z = -0.22f + std::abs(i) * 0.08f;
        cyl(m, "metal_dark", V3(x, 0.84f, z), V3(x, 1.08f, z), 0.03f, 0.03f, 8, false, false, 2);
        m.frame(V3(x, 1.3f, z), rotY(-i * 22.0f));
        box(m, "metal_dark", V3(0), V3(0.6f, 0.42f, 0.05f), 2);
        box(m, i == 0 ? "screen" : "screen", V3(0, 0, 0.027f), V3(0.54f, 0.36f, 0.005f), 0);
        m.reset();
    }
}
static void mCentrifuge(Mesh& m) {
    cyl(m, "metal_dark", V3(0, 0, 0), V3(0, 0.1f, 0), 0.3f, 0.28f, 32, false, true, 4);
    torus(m, "hazard", V3(0, 0.1f, 0), 0.25f, 0.02f, 32, 8);
    cyl(m, "metal_light", V3(0, 0.1f, 0), V3(0, 0.28f, 0), 0.05f, 0.05f, 12, false, false, 4);
    cyl(m, "metal_light", V3(0, 0.28f, 0), V3(0, 0.34f, 0), 0.1f, 0.08f, 24, true, true, 4);
    for (int i = 0; i < 6; i++) {
        float a = i * 60 * D2R; V3 d(std::cos(a), 0, std::sin(a));
        cyl(m, "paint_white", V3(0, 0.31f, 0) + d * 0.06f, d * 0.26f + V3(0, 0.35f, 0), 0.018f, 0.016f, 8, false, false, 4);
        cyl(m, "metal_light", d * 0.27f + V3(0, 0.29f, 0), d * 0.29f + V3(0, 0.38f, 0), 0.036f, 0.036f, 12, true, false, 4);
        cyl(m, "energy", d * 0.29f + V3(0, 0.38f, 0), d * 0.3f + V3(0, 0.47f, 0), 0.028f, 0.028f, 12, false, true, 0);
    }
}
static void mResearchTable(Mesh& m) {
    box(m, "metal_light", V3(0, 0.9f, 0), V3(2.4f, 0.06f, 1.2f), 1.2f);
    box(m, "hazard", V3(0, 0.855f, 0.595f), V3(2.3f, 0.03f, 0.01f), 2);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) box(m, "metal_dark", V3(sx * 1.1f, 0.435f, sz * 0.5f), V3(0.08f, 0.87f, 0.08f), 2);
    box(m, "metal_dark", V3(0, 0.25f, 0), V3(2.25f, 0.04f, 1.05f), 1.5f);
    box(m, "paint_blue", V3(-0.6f, 0.395f, 0), V3(0.6f, 0.25f, 0.4f), 2);
    box(m, "crate", V3(0.5f, 0.42f, 0.05f), V3(0.45f, 0.3f, 0.45f), 0);
    // microscope
    V3 ms(-0.65f, 0.93f, -0.15f);
    box(m, "paint_white", ms + V3(0, 0.025f, 0), V3(0.22f, 0.05f, 0.3f), 3);
    box(m, "paint_white", ms + V3(0, 0.22f, -0.11f), V3(0.07f, 0.38f, 0.08f), 3);
    box(m, "metal_dark", ms + V3(0, 0.15f, 0.02f), V3(0.18f, 0.02f, 0.16f), 3);
    cyl(m, "metal_dark", ms + V3(0, 0.36f, -0.06f), ms + V3(0, 0.52f, 0.06f), 0.035f, 0.03f, 12, true, true, 4);
    cyl(m, "metal_light", ms + V3(0, 0.3f, 0.02f), ms + V3(0, 0.2f, 0.02f), 0.025f, 0.015f, 10, false, true, 4);
    // tablet + sample tray
    box(m, "metal_dark", V3(-1.0f, 0.94f, 0.3f), V3(0.3f, 0.015f, 0.22f), 3);
    floorRect(m, "screen", 0.9485f, -1.13f, -0.87f, 0.21f, 0.39f, 1, 0);
    box(m, "metal_light", V3(-0.1f, 0.945f, 0.32f), V3(0.42f, 0.03f, 0.28f), 3);
    for (int i = 0; i < 4; i++) cyl(m, "glass", V3(-0.25f + i * 0.1f, 0.96f, 0.32f), V3(-0.25f + i * 0.1f, 1.08f, 0.32f), 0.02f, 0.02f, 10, false, true, 0);
}
static void mServerRack(Mesh& m) {
    box(m, "metal_dark", V3(0, 1.05f, 0), V3(0.8f, 2.1f, 0.9f), 1.5f);
    box(m, "server", V3(0, 1.05f, 0.452f), V3(0.7f, 1.95f, 0.01f), 0);
    for (float x : {-0.36f, 0.36f}) cyl(m, "metal_light", V3(x, 0.4f, 0.47f), V3(x, 1.7f, 0.47f), 0.015f, 0.015f, 8, true, true, 4);
    floorRect(m, "grate", 2.101f, -0.32f, 0.32f, -0.38f, 0.38f, 1, 2);
    for (float x : {-0.3f, 0.3f}) for (float z : {-0.35f, 0.35f}) box(m, "rubber", V3(x, 0.02f, z), V3(0.1f, 0.04f, 0.1f), 4);
    cyl(m, "rubber", V3(0.2f, 2.1f, -0.3f), V3(0.25f, 2.6f, -0.4f), 0.04f, 0.04f, 8, false, false, 3);
    cyl(m, "rubber", V3(-0.15f, 2.1f, -0.3f), V3(-0.25f, 2.7f, -0.42f), 0.03f, 0.03f, 8, false, false, 3);
    box(m, "warning", V3(0.405f, 1.7f, 0.1f), V3(0.01f, 0.2f, 0.2f), 0);
}
static void mLabChair(Mesh& m) {
    for (int i = 0; i < 5; i++) {
        float a = (i * 72 + 90) * D2R; V3 d(std::cos(a), 0, std::sin(a));
        cyl(m, "metal_dark", V3(0, 0.1f, 0), d * 0.33f + V3(0, 0.07f, 0), 0.025f, 0.02f, 8, false, false, 4);
        sphere(m, "rubber", d * 0.33f + V3(0, 0.04f, 0), V3(0.04f), 8, 6);
    }
    cyl(m, "metal_light", V3(0, 0.08f, 0), V3(0, 0.44f, 0), 0.035f, 0.03f, 12, true, false, 4);
    box(m, "fabric", V3(0, 0.48f, 0.02f), V3(0.5f, 0.08f, 0.48f), 2);
    m.frame(V3(0, 0.82f, -0.25f), rotX(-8));
    box(m, "fabric", V3(0), V3(0.46f, 0.55f, 0.07f), 2);
    m.reset();
    box(m, "metal_dark", V3(0, 0.62f, -0.24f), V3(0.06f, 0.28f, 0.04f), 4);
    for (int sd = -1; sd <= 1; sd += 2) {
        box(m, "metal_dark", V3(0.25f * sd, 0.6f, 0.0f), V3(0.03f, 0.2f, 0.03f), 4);
        box(m, "rubber", V3(0.25f * sd, 0.71f, 0.02f), V3(0.06f, 0.03f, 0.3f), 4);
    }
}
static void mWallTerminal(Mesh& m) {   // origin = centre of the back plate
    box(m, "metal_light", V3(0, 0, 0.06f), V3(0.7f, 0.95f, 0.12f), 2);
    box(m, "metal_dark", V3(0, 0.14f, 0.121f), V3(0.6f, 0.45f, 0.01f), 2);
    box(m, "screen", V3(0, 0.14f, 0.127f), V3(0.54f, 0.39f, 0.005f), 0);
    box(m, "keyboard", V3(0, -0.27f, 0.125f), V3(0.42f, 0.2f, 0.01f), 0);
    box(m, "hazard", V3(0, -0.44f, 0.122f), V3(0.68f, 0.05f, 0.01f), 2);
    box(m, "led_red", V3(0.28f, -0.3f, 0.127f), V3(0.04f, 0.04f, 0.01f), 0);
    box(m, "led_green", V3(0.28f, -0.22f, 0.127f), V3(0.04f, 0.04f, 0.01f), 0);
    cyl(m, "rubber", V3(0.25f, 0.47f, 0.04f), V3(0.25f, 1.4f, 0.04f), 0.025f, 0.025f, 8, false, false, 3);
}
static void mSupplyCrates(Mesh& m) {
    box(m, "crate", V3(0, 0.35f, 0), V3(1.0f, 0.7f, 0.7f), 0);
    m.frame(V3(0.05f, 1.0f, 0.03f), rotY(9)); box(m, "crate", V3(0), V3(0.8f, 0.6f, 0.6f), 0); m.reset();
    m.frame(V3(0.95f, 0.25f, 0.15f), rotY(-14)); box(m, "crate", V3(0), V3(0.6f, 0.5f, 0.5f), 0); m.reset();
    m.frame(V3(-0.15f, 1.42f, 0.0f), rotY(-6)); box(m, "paint_white", V3(0), V3(0.45f, 0.24f, 0.35f), 3);
    box(m, "hazard", V3(0, 0, 0.176f), V3(0.4f, 0.05f, 0.005f), 3); m.reset();
    for (float x : {-0.4f, 0.4f}) box(m, "rubber", V3(x, 0.71f, 0), V3(0.05f, 0.02f, 0.72f), 4);
}
static void mOverheadLamp(Mesh& m) {   // origin = ceiling mount, hangs down
    box(m, "metal_dark", V3(0, -0.04f, 0), V3(0.35f, 0.08f, 0.35f), 3);
    cyl(m, "metal_light", V3(0, -0.08f, 0), V3(0, -0.9f, 0), 0.02f, 0.02f, 8, false, false, 4);
    cyl(m, "metal_dark", V3(0, -0.9f, 0), V3(0, -0.98f, 0), 0.08f, 0.12f, 16, true, false, 4);
    cyl(m, "paint_green", V3(0, -0.98f, 0), V3(0, -1.2f, 0), 0.12f, 0.45f, 32, false, false, 2);
    cyl(m, "lamp_spot", V3(0, -1.17f, 0), V3(0, -1.18f, 0), 0.4f, 0.4f, 32, false, true, 0);
    torus(m, "metal_dark", V3(0, -1.2f, 0), 0.45f, 0.02f, 32, 6);
}
static void mEmergencyBeacon(Mesh& m) {   // origin = wall mount centre
    box(m, "metal_dark", V3(0, 0, 0.03f), V3(0.36f, 0.36f, 0.06f), 3);
    box(m, "hazard", V3(0, 0, 0.065f), V3(0.3f, 0.3f, 0.01f), 3);
    box(m, "metal_dark", V3(0, -0.06f, 0.2f), V3(0.08f, 0.08f, 0.3f), 3);
    cyl(m, "metal_dark", V3(0, -0.12f, 0.35f), V3(0, -0.05f, 0.35f), 0.13f, 0.13f, 20, true, false, 4);
    sphere(m, "lamp_point", V3(0, -0.05f, 0.35f), V3(0.12f, 0.2f, 0.12f), 18, 8, 0, 90);
    for (float y : {0.02f, 0.09f}) torus(m, "metal_light", V3(0, y, 0.35f), 0.125f - y * 0.4f, 0.008f, 20, 6);
    for (int i = 0; i < 4; i++) { float a = i * 90 * D2R; cyl(m, "metal_light", V3(std::cos(a) * 0.125f, -0.05f, 0.35f + std::sin(a) * 0.125f), V3(std::cos(a) * 0.02f, 0.15f, 0.35f + std::sin(a) * 0.02f), 0.008f, 0.008f, 6, false, false, 4); }
}
static void mHangingCables(Mesh& m) {   // origin = ceiling mount
    box(m, "metal_dark", V3(0, -0.05f, 0), V3(0.5f, 0.1f, 0.35f), 3);
    struct Cb { float x, z, len, ax, az; const char* mat; };
    Cb cbs[5] = {{-0.15f, -0.08f, 2.4f, 0.35f, 0.2f, "rubber"}, {0.0f, 0.05f, 2.9f, -0.25f, 0.3f, "rubber"}, {0.15f, -0.05f, 2.1f, 0.2f, -0.35f, "paint_red"},
                 {0.08f, 0.1f, 2.6f, 0.45f, -0.1f, "rubber"}, {-0.1f, 0.12f, 1.8f, -0.4f, -0.25f, "paint_yellow"}};
    for (auto& c : cbs) {
        const int N = 14; V3 prev(c.x, -0.08f, c.z);
        for (int i = 1; i <= N; i++) {
            float t = (float)i / N;
            V3 p(c.x + c.ax * std::sin(t * PI * 0.9f), -0.08f - c.len * t, c.z + c.az * std::sin(t * PI * 1.4f));
            cyl(m, c.mat, prev, p, 0.024f, 0.024f, 8, false, i == N, 4);
            prev = p;
        }
        cyl(m, "copper", prev, prev + V3(0.01f, -0.08f, 0.0f), 0.012f, 0.004f, 6, false, false, 4);
    }
    m.frame(V3(0.45f, -0.4f, 0.3f), mmul(rotX(48), rotZ(12)));
    box(m, "ceiling", V3(0), V3(0.6f, 0.03f, 0.6f), 1.5f);
    m.reset();
}
static void mBayHatch(Mesh& m) {
    box(m, "metal_light", V3(0, 1.3f, 0), V3(2.1f, 2.6f, 0.15f), 1.0f);
    box(m, "hazard", V3(0, 0.3f, 0.08f), V3(1.95f, 0.3f, 0.01f), 1.5f);
    box(m, "metal_dark", V3(0.0f, 1.45f, 0.08f), V3(0.06f, 2.0f, 0.015f), 2);
    for (float y : {0.75f, 2.2f}) box(m, "metal_dark", V3(0, y, 0.085f), V3(1.95f, 0.07f, 0.03f), 2);
    box(m, "metal_dark", V3(0.55f, 1.6f, 0.085f), V3(0.42f, 0.32f, 0.02f), 2);
    box(m, "screen_red", V3(0.55f, 1.6f, 0.097f), V3(0.36f, 0.26f, 0.005f), 0);
    box(m, "metal_dark", V3(-0.75f, 1.25f, 0.11f), V3(0.07f, 0.45f, 0.07f), 3);
    box(m, "led_red", V3(-0.75f, 1.6f, 0.1f), V3(0.08f, 0.04f, 0.02f), 0);
}

// ---------------------------------------------------------------- scene 2 : engine / reactor core
static void mReactorRoom(Mesh& m) {
    const float X = 11, Z = 11, H = 7, wu = 1 / 3.0f;
    floorRect(m, "floor2", 0, -X, X, -Z, Z, 1, 0.5f);
    floorRect(m, "grate", H, -X, X, -Z, Z, -1, 0.5f);
    wallZ(m, "reactor_wall", -Z, -X, X, 0, H, 1, wu);
    wallZ(m, "reactor_wall", Z, -X, X, 0, H, -1, wu);
    wallX(m, "reactor_wall", X, -Z, Z, 0, H, -1, wu);
    // west wall with the blast-door opening z[1.5,4.5] y[0,3.6]
    wallX(m, "reactor_wall", -X, -Z, 1.5f, 0, H, 1, wu); wallX(m, "reactor_wall", -X, 4.5f, Z, 0, H, 1, wu);
    wallX(m, "reactor_wall", -X, 1.5f, 4.5f, 3.6f, H, 1, wu);
    floorRect(m, "floor2", 0, -X - 3, -X, 1.5f, 4.5f, 1, 0.5f);
    floorRect(m, "metal_dark", 3.6f, -X - 3, -X, 1.5f, 4.5f, -1, 1);
    wallZ(m, "metal_dark", 1.5f, -X - 3, -X, 0, 3.6f, 1, 1);
    wallZ(m, "metal_dark", 4.5f, -X - 3, -X, 0, 3.6f, -1, 1);
    wallX(m, "rust", -X - 3, 1.5f, 4.5f, 0, 3.6f, 1, 0.5f);
    for (float z : {1.3f, 4.7f}) box(m, "hazard", V3(-X + 0.47f, 1.85f, z), V3(0.1f, 3.7f, 0.3f), 1.5f);
    box(m, "hazard", V3(-X + 0.47f, 3.8f, 3.0f), V3(0.1f, 0.3f, 3.7f), 1.5f);
    floorRect(m, "hazard", 0.005f, -X + 0.5f, -X + 2.0f, 1.3f, 4.7f, 1, 0.8f);
    annulus(m, "hazard", V3(0, 0.006f, -2), 3.5f, 3.95f, 64, 0.8f);
    for (float x : {-6.0f, 6.0f}) floorRect(m, "light_panel", H - 0.02f, x - 0.35f, x + 0.35f, -8, 8, -1, 0);
    // overhead girders
    for (float z = -9; z <= 9; z += 4.5f) box(m, "metal_dark", V3(0, H - 0.25f, z), V3(2 * X, 0.5f, 0.3f), 1);
    cyl(m, "copper", V3(-X + 0.3f, H - 0.9f, -Z), V3(-X + 0.3f, H - 0.9f, Z), 0.15f, 0.15f, 14, false, false, 1);
    cyl(m, "paint_green", V3(-X, H - 1.4f, -Z + 0.3f), V3(X, H - 1.4f, -Z + 0.3f), 0.12f, 0.12f, 12, false, false, 1);
}
static void mReactorCore(Mesh& m) {
    cyl(m, "metal_dark", V3(0, 0, 0), V3(0, 0.4f, 0), 2.2f, 2.1f, 48, false, true, 1);
    cyl(m, "metal_light", V3(0, 0.4f, 0), V3(0, 0.7f, 0), 1.9f, 1.8f, 48, false, true, 1);
    cyl(m, "energy", V3(0, 0.7f, 0), V3(0, 6.2f, 0), 1.38f, 1.38f, 48, false, false, 0.5f);
    for (int i = 0; i < 12; i++) {
        float a = i * 30.0f;
        V3 p(1.42f * std::cos(a * D2R), 3.45f, 1.42f * std::sin(a * D2R));
        m.frame(p, rotY(-a)); box(m, "metal_dark", V3(0), V3(0.18f, 5.5f, 0.42f), 1); m.reset();
    }
    for (float y : {0.9f, 1.8f, 3.4f, 5.0f, 6.0f}) torus(m, "metal_light", V3(0, y, 0), 1.5f, 0.12f, 48, 10);
    cyl(m, "metal_dark", V3(0, 6.2f, 0), V3(0, 6.6f, 0), 1.6f, 0.9f, 48, false, true, 1);
    cyl(m, "copper", V3(0, 6.6f, 0), V3(0, 7.0f, 0), 0.5f, 0.5f, 24, false, false, 1);
    for (int i = 0; i < 4; i++) {
        float a = (i * 90 + 45) * D2R; V3 d(std::cos(a), 0, std::sin(a));
        cyl(m, "copper", d * 1.5f + V3(0, 1.2f, 0), d * 2.6f + V3(0, 1.2f, 0), 0.16f, 0.16f, 14, false, false, 1);
        cyl(m, "copper", d * 2.6f + V3(0, 1.32f, 0), d * 2.6f + V3(0, 0.0f, 0), 0.16f, 0.16f, 14, true, false, 1);
        torus(m, "metal_dark", d * 2.6f + V3(0, 0.25f, 0), 0.19f, 0.04f, 14, 6);
    }
    box(m, "warning", V3(0, 1.25f, 2.02f), V3(0.6f, 0.6f, 0.02f), 0);
}
static void mSafetyRailing(Mesh& m) {
    const float R = 3.3f;
    for (int i = 0; i < 24; i++) {
        float a = i * 15 * D2R; V3 d(std::cos(a) * R, 0, std::sin(a) * R);
        cyl(m, "paint_yellow", d, d + V3(0, 1.1f, 0), 0.04f, 0.04f, 8, false, true, 2);
    }
    torus(m, "paint_yellow", V3(0, 1.1f, 0), R, 0.04f, 96, 8);
    torus(m, "paint_yellow", V3(0, 0.6f, 0), R, 0.03f, 96, 6);
    torus(m, "metal_dark", V3(0, 0.08f, 0), R, 0.05f, 96, 6);
}
static void mEnergyCore(Mesh& m) {
    cyl(m, "metal_dark", V3(0, 0, 0), V3(0, 0.45f, 0), 0.65f, 0.6f, 32, false, true, 2);
    cyl(m, "hazard", V3(0, 0.45f, 0), V3(0, 0.55f, 0), 0.56f, 0.56f, 32, false, true, 3);
    sphere(m, "energy", V3(0, 1.2f, 0), V3(0.42f), 32, 20);
    for (int i = 0; i < 4; i++) { float a = (i * 90 + 45) * D2R; V3 d(std::cos(a) * 0.52f, 0, std::sin(a) * 0.52f); cyl(m, "metal_light", d + V3(0, 0.55f, 0), d + V3(0, 1.85f, 0), 0.04f, 0.04f, 10, false, false, 3); }
    for (float y : {0.8f, 1.6f}) torus(m, "metal_light", V3(0, y, 0), 0.52f, 0.035f, 32, 8);
    torus(m, "copper", V3(0, 1.2f, 0), 0.6f, 0.03f, 40, 8, rotX(90));
    torus(m, "copper", V3(0, 1.2f, 0), 0.6f, 0.03f, 40, 8, rotZ(90));
    cyl(m, "metal_dark", V3(0, 1.85f, 0), V3(0, 2.05f, 0), 0.6f, 0.5f, 32, true, true, 2);
    cyl(m, "energy", V3(0, 2.05f, 0), V3(0, 2.12f, 0), 0.2f, 0.18f, 20, false, true, 0);
    box(m, "screen", V3(0, 0.25f, 0.62f), V3(0.3f, 0.18f, 0.02f), 0);
}
static void mTurbineRotor(Mesh& m) {   // origin = hub centre, spins about local Z
    cyl(m, "metal_light", V3(0, 0, -0.25f), V3(0, 0, 0.25f), 0.32f, 0.32f, 32, true, true, 3);
    cyl(m, "paint_red", V3(0, 0, 0.25f), V3(0, 0, 0.62f), 0.3f, 0.03f, 32, false, false, 3);
    for (int k = 0; k < 6; k++) {
        m.frame(V3(0), mmul(rotZ(k * 60.0f), rotY(25)));
        box(m, "metal_light", V3(0, 0.92f, 0), V3(0.4f, 1.25f, 0.05f), 1.5f);
        box(m, "hazard", V3(0, 1.45f, 0), V3(0.41f, 0.2f, 0.055f), 2);
        m.reset();
    }
    torus(m, "metal_dark", V3(0), 1.62f, 0.1f, 64, 10, rotX(90));
}
static void mTurbineHousing(Mesh& m) {   // rotor hub sits at local (0,1.75,0)
    box(m, "metal_dark", V3(0, 0.1f, -0.4f), V3(4.2f, 0.2f, 1.6f), 1);
    for (int sd = -1; sd <= 1; sd += 2) {
        box(m, "metal_dark", V3(2.0f * sd, 1.95f, -0.4f), V3(0.3f, 3.7f, 0.5f), 1);
        box(m, "hazard", V3(2.0f * sd, 0.55f, -0.4f), V3(0.32f, 0.5f, 0.52f), 2);
    }
    box(m, "metal_dark", V3(0, 3.9f, -0.4f), V3(4.3f, 0.3f, 0.5f), 1);
    cyl(m, "metal_dark", V3(0, 1.75f, -1.0f), V3(0, 1.75f, -0.28f), 0.4f, 0.3f, 24, true, true, 2);
    box(m, "paint_green", V3(0, 1.75f, -1.45f), V3(1.0f, 1.0f, 0.9f), 2);
    box(m, "metal_dark", V3(0, 0.72f, -1.45f), V3(0.5f, 1.1f, 0.5f), 2);
    torus(m, "metal_light", V3(0, 1.75f, -0.15f), 1.82f, 0.06f, 64, 8, rotX(90));
    box(m, "warning", V3(0, 1.75f, -0.995f), V3(0.5f, 0.5f, 0.01f), 0);
}
static void mBlastDoor(Mesh& m) {
    box(m, "metal_dark", V3(0, 1.8f, 0), V3(3.2f, 3.6f, 0.4f), 0.8f);
    m.frame(V3(0, 0.45f, 0.205f));
    box(m, "hazard", V3(0), V3(3.0f, 0.55f, 0.01f), 1);
    m.reset();
    for (float y : {1.2f, 2.4f, 3.3f}) box(m, "metal_light", V3(0, y, 0.22f), V3(3.0f, 0.12f, 0.06f), 1.5f);
    for (float x : {-1.2f, 1.2f}) box(m, "metal_light", V3(x, 2.0f, 0.22f), V3(0.12f, 2.9f, 0.06f), 1.5f);
    torus(m, "metal_light", V3(0, 1.8f, 0.3f), 0.45f, 0.05f, 40, 8, rotX(90));
    for (int i = 0; i < 4; i++) { float a = i * 90 * D2R; cyl(m, "metal_light", V3(0, 1.8f, 0.3f), V3(std::cos(a) * 0.45f, 1.8f + std::sin(a) * 0.45f, 0.3f), 0.025f, 0.025f, 8, false, false, 3); }
    cyl(m, "metal_dark", V3(0, 1.8f, 0.2f), V3(0, 1.8f, 0.34f), 0.12f, 0.1f, 20, false, true, 3);
    box(m, "led_red", V3(1.35f, 3.3f, 0.21f), V3(0.18f, 0.1f, 0.02f), 0);
    box(m, "led_green", V3(-1.35f, 3.3f, 0.21f), V3(0.18f, 0.1f, 0.02f), 0);
}
static void mControlDesk(Mesh& m) {
    box(m, "paint_blue", V3(0, 0.42f, -0.1f), V3(2.6f, 0.84f, 0.7f), 1.5f);
    box(m, "metal_dark", V3(0, 0.05f, 0.24f), V3(2.56f, 0.1f, 0.04f), 2);
    m.frame(V3(0, 0.88f, 0.08f), rotX(16));
    box(m, "metal_dark", V3(0), V3(2.7f, 0.08f, 0.8f), 2);
    box(m, "keyboard", V3(-0.6f, 0.045f, 0.12f), V3(1.0f, 0.015f, 0.32f), 0);
    for (int i = 0; i < 8; i++) box(m, i % 3 == 0 ? "led_red" : "led_green", V3(0.25f + i * 0.13f, 0.05f, 0.18f), V3(0.08f, 0.03f, 0.08f), 0);
    box(m, "screen", V3(0.7f, 0.045f, -0.12f), V3(0.9f, 0.01f, 0.25f), 0);
    m.reset();
    box(m, "metal_dark", V3(0, 1.0f, -0.42f), V3(2.6f, 0.2f, 0.1f), 2);
    for (int i = -1; i <= 1; i += 2) {
        m.frame(V3(i * 0.68f, 1.55f, -0.4f), rotY(-i * 10.0f));
        box(m, "metal_dark", V3(0), V3(1.25f, 0.78f, 0.06f), 2);
        box(m, i < 0 ? "screen" : "screen_red", V3(0, 0, 0.033f), V3(1.15f, 0.68f, 0.005f), 0);
        m.reset();
    }
    cyl(m, "paint_red", V3(1.4f, 0.84f, 0.1f), V3(1.4f, 1.05f, 0.1f), 0.05f, 0.05f, 12, false, true, 3);
    sphere(m, "led_red", V3(1.4f, 1.08f, 0.1f), V3(0.06f), 12, 6, 0, 90);
}
static void mCoolantPipes(Mesh& m) {   // runs along local X, wall behind at z = -0.6
    const float L = 5.0f;
    cyl(m, "paint_blue", V3(-L, 0.6f, 0), V3(L, 0.6f, 0), 0.18f, 0.18f, 20, true, true, 1);
    cyl(m, "paint_blue", V3(-L, 1.15f, -0.1f), V3(L, 1.15f, -0.1f), 0.16f, 0.16f, 20, true, true, 1);
    cyl(m, "copper", V3(-L, 2.3f, -0.2f), V3(L, 2.3f, -0.2f), 0.3f, 0.3f, 24, true, true, 1);
    for (float x : {-L + 0.6f, L - 0.6f}) {
        cyl(m, "copper", V3(x, 2.3f, -0.2f), V3(x, 7.0f, -0.2f), 0.26f, 0.26f, 24, false, false, 1);
        cyl(m, "paint_blue", V3(x + 0.6f, 0.6f, 0), V3(x + 0.6f, 7.0f, -0.25f), 0.12f, 0.12f, 16, false, false, 1);
    }
    for (float x = -L + 1; x < L; x += 1.6f) {
        cyl(m, "metal_dark", V3(x, 0.6f, 0), V3(x + 0.1f, 0.6f, 0), 0.23f, 0.23f, 20, true, true, 2);
        cyl(m, "metal_dark", V3(x + 0.4f, 2.3f, -0.2f), V3(x + 0.52f, 2.3f, -0.2f), 0.36f, 0.36f, 24, true, true, 2);
        box(m, "metal_dark", V3(x, 0.3f, -0.3f), V3(0.12f, 0.6f, 0.6f), 2);
    }
    for (float x : {-2.0f, 1.5f}) {
        cyl(m, "metal_dark", V3(x, 1.15f, 0.05f), V3(x, 1.15f, 0.32f), 0.04f, 0.04f, 8, false, false, 3);
        torus(m, "paint_red", V3(x, 1.15f, 0.34f), 0.15f, 0.025f, 24, 6, rotX(90));
    }
    box(m, "warning", V3(0.0f, 1.65f, -0.35f), V3(0.6f, 0.6f, 0.02f), 0);
}
static void mPowerCabinet(Mesh& m) {
    box(m, "paint_green", V3(0, 1.1f, 0), V3(1.6f, 2.2f, 0.6f), 1.5f);
    for (float x : {-0.4f, 0.4f}) {
        box(m, "metal_dark", V3(x, 1.1f, 0.305f), V3(0.76f, 2.1f, 0.01f), 2);
        box(m, "paint_green", V3(x, 1.1f, 0.31f), V3(0.72f, 2.04f, 0.01f), 1.5f);
        box(m, "metal_light", V3(x + (x < 0 ? 0.3f : -0.3f), 1.1f, 0.33f), V3(0.04f, 0.3f, 0.04f), 3);
    }
    box(m, "warning", V3(-0.4f, 1.6f, 0.318f), V3(0.4f, 0.4f, 0.005f), 0);
    box(m, "screen", V3(0.4f, 1.7f, 0.318f), V3(0.4f, 0.25f, 0.005f), 0);
    box(m, "led_green", V3(0.3f, 1.4f, 0.32f), V3(0.05f, 0.05f, 0.01f), 0);
    box(m, "led_red", V3(0.45f, 1.4f, 0.32f), V3(0.05f, 0.05f, 0.01f), 0);
    for (float x : {-0.55f, -0.2f, 0.2f, 0.55f}) cyl(m, x < 0 ? "copper" : "rubber", V3(x, 2.2f, -0.1f), V3(x, 7.0f, -0.1f), 0.07f, 0.07f, 12, false, false, 1);
    box(m, "metal_dark", V3(0, 2.3f, -0.1f), V3(1.4f, 0.2f, 0.3f), 2);
    box(m, "metal_dark", V3(0, 0.05f, 0), V3(1.7f, 0.1f, 0.7f), 2);
}
static void mGasTanks(Mesh& m) {
    box(m, "metal_dark", V3(0, 0.05f, 0), V3(1.7f, 0.1f, 0.6f), 2);
    for (float x : {-0.82f, 0.82f}) box(m, "metal_dark", V3(x, 0.9f, -0.25f), V3(0.06f, 1.8f, 0.06f), 3);
    for (float y : {0.6f, 1.4f}) box(m, "metal_dark", V3(0, y, -0.27f), V3(1.7f, 0.05f, 0.05f), 3);
    const char* mats[3] = {"paint_red", "paint_blue", "paint_yellow"};
    for (int i = 0; i < 3; i++) {
        float x = -0.53f + i * 0.53f;
        cyl(m, mats[i], V3(x, 0.1f, 0), V3(x, 1.5f, 0), 0.22f, 0.22f, 24, true, false, 1);
        sphere(m, mats[i], V3(x, 1.5f, 0), V3(0.22f, 0.12f, 0.22f), 24, 6, 0, 90);
        cyl(m, "metal_light", V3(x, 1.6f, 0), V3(x, 1.75f, 0), 0.04f, 0.04f, 10, false, true, 4);
        cyl(m, "metal_light", V3(x, 1.7f, 0), V3(x + 0.1f, 1.7f, 0.0f), 0.025f, 0.025f, 8, false, true, 4);
        cyl(m, "hazard", V3(x, 1.0f, 0), V3(x, 1.12f, 0), 0.225f, 0.225f, 24, false, false, 3);
    }
    cyl(m, "metal_dark", V3(-0.85f, 0.6f, 0.05f), V3(0.85f, 0.6f, 0.05f), 0.015f, 0.015f, 6, false, false, 4);
}
static void mAlarmSiren(Mesh& m) {   // origin = wall mount centre
    box(m, "metal_dark", V3(0, 0, 0.04f), V3(0.5f, 0.5f, 0.08f), 3);
    box(m, "hazard", V3(0, 0, 0.085f), V3(0.42f, 0.42f, 0.01f), 3);
    cyl(m, "metal_dark", V3(0, 0, 0.08f), V3(0, 0, 0.28f), 0.1f, 0.1f, 16, false, false, 4);
    cyl(m, "paint_red", V3(0, 0, 0.28f), V3(0, 0, 0.4f), 0.2f, 0.22f, 24, true, false, 3);
    sphere(m, "lamp_point", V3(0, 0, 0.4f), V3(0.2f, 0.2f, 0.16f), 20, 8, -90, 90, -90, 90);
    for (int i = 0; i < 3; i++) torus(m, "metal_dark", V3(0, 0, 0.42f + i * 0.04f), 0.2f - i * 0.05f, 0.01f, 24, 6, rotX(90));
    cyl(m, "rubber", V3(0.2f, 0.25f, 0.04f), V3(0.2f, 1.4f, 0.04f), 0.03f, 0.03f, 8, false, false, 3);
}
static void mFloodlight(Mesh& m) {   // origin = ceiling mount; housing aims down 23 degrees towards +Z
    box(m, "metal_dark", V3(0, -0.04f, 0), V3(0.5f, 0.08f, 0.5f), 3);
    cyl(m, "metal_light", V3(0, -0.08f, 0), V3(0, -0.45f, 0), 0.045f, 0.045f, 10, false, false, 4);
    box(m, "metal_dark", V3(0, -0.47f, 0), V3(0.74f, 0.05f, 0.08f), 3);
    for (int sd = -1; sd <= 1; sd += 2) box(m, "metal_dark", V3(0.35f * sd, -0.62f, 0), V3(0.05f, 0.33f, 0.08f), 3);
    m.frame(V3(0, -0.7f, 0), rotX(23));
    cyl(m, "metal_dark", V3(0, 0, -0.32f), V3(0, 0, 0.15f), 0.2f, 0.29f, 28, true, false, 2);
    cyl(m, "lamp_spot", V3(0, 0, 0.15f), V3(0, 0, 0.17f), 0.27f, 0.27f, 28, false, true, 0);
    torus(m, "metal_light", V3(0, 0, 0.16f), 0.285f, 0.025f, 28, 6, rotX(90));
    for (int i = 0; i < 4; i++) box(m, "metal_light", V3(-0.15f + i * 0.1f, 0, -0.38f), V3(0.02f, 0.3f, 0.12f), 4);
    m.reset();
}
static void mWarningSign(Mesh& m) {   // origin = ceiling mount
    for (float x : {-0.45f, 0.45f}) {
        box(m, "metal_dark", V3(x, -0.03f, 0), V3(0.12f, 0.06f, 0.12f), 4);
        for (int i = 0; i < 6; i++) torus(m, "metal_light", V3(x, -0.1f - i * 0.13f, 0), 0.04f, 0.01f, 10, 5, i % 2 ? rotX(90) : rotZ(90));
    }
    box(m, "warning", V3(0, -1.2f, 0), V3(1.25f, 0.75f, 0.04f), 0);
    box(m, "metal_dark", V3(0, -0.8f, 0), V3(1.3f, 0.05f, 0.06f), 3);
}
static void mToolCart(Mesh& m) {
    for (float y : {0.3f, 0.85f}) box(m, "paint_red", V3(0, y, 0), V3(1.1f, 0.05f, 0.6f), 2);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        box(m, "metal_dark", V3(sx * 0.52f, 0.5f, sz * 0.27f), V3(0.04f, 0.8f, 0.04f), 4);
        cyl(m, "rubber", V3(sx * 0.48f - 0.03f, 0.06f, sz * 0.25f), V3(sx * 0.48f + 0.03f, 0.06f, sz * 0.25f), 0.06f, 0.06f, 12, true, true, 4);
    }
    cyl(m, "metal_light", V3(-0.65f, 0.9f, -0.27f), V3(-0.65f, 0.9f, 0.27f), 0.02f, 0.02f, 8, true, true, 4);
    for (int sd = -1; sd <= 1; sd += 2) box(m, "metal_light", V3(-0.6f, 0.9f, 0.27f * sd), V3(0.12f, 0.02f, 0.02f), 4);
    box(m, "paint_blue", V3(0.15f, 1.0f, 0), V3(0.55f, 0.25f, 0.3f), 2);
    box(m, "metal_dark", V3(0.15f, 1.15f, 0), V3(0.3f, 0.04f, 0.04f), 4);
    m.frame(V3(-0.3f, 0.88f, 0.1f), rotY(30)); box(m, "metal_light", V3(0), V3(0.3f, 0.015f, 0.04f), 4); m.reset();
    m.frame(V3(-0.25f, 0.88f, -0.12f), rotY(-20)); box(m, "paint_yellow", V3(0), V3(0.25f, 0.03f, 0.05f), 4); m.reset();
    box(m, "crate", V3(0, 0.45f, 0), V3(0.7f, 0.25f, 0.4f), 0);
}

// =====================================================================================
//  SOUNDS
// =====================================================================================
static const int RATE = 22050;
static uint32_t g_rng = 12345;
static float nrand() { g_rng = g_rng * 1664525u + 1013904223u; return ((g_rng >> 8) & 0xFFFF) / 32767.5f - 1.0f; }
static void writeWav(const std::string& name, std::vector<float> s) {
    float peak = 1e-6f; for (float v : s) peak = std::max(peak, std::fabs(v));
    for (float& v : s) v = v / peak * 0.9f;
    std::string path = OUT + "/sounds/" + name + ".wav";
    FILE* f = fopen(path.c_str(), "wb");
    uint32_t dataBytes = (uint32_t)s.size() * 2, riff = 36 + dataBytes, fmtLen = 16, rate = RATE, bps = RATE * 2;
    uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtLen, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&bps, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
    for (float v : s) { int16_t q = (int16_t)(clamp01(v * 0.5f + 0.5f) * 65535.0f - 32768.0f); fwrite(&q, 2, 1, f); }
    fclose(f);
    printf("  sound    %s\n", path.c_str());
}
// seamless loop: generate len+fade seconds and cross-fade the tail into the head
template <class F> static std::vector<float> synthLoop(float len, float fade, F f) {
    int N = (int)(len * RATE), Fd = (int)(fade * RATE);
    std::vector<float> raw(N + Fd);
    for (int i = 0; i < N + Fd; i++) raw[i] = f((float)i / RATE);
    std::vector<float> out(raw.begin(), raw.begin() + N);
    for (int i = 0; i < Fd; i++) { float t = (float)i / Fd; out[i] = raw[i] * t + raw[N + i] * (1 - t); }
    return out;
}
template <class F> static std::vector<float> synth(float len, F f) {
    std::vector<float> s((size_t)(len * RATE));
    for (size_t i = 0; i < s.size(); i++) s[i] = f((float)i / RATE);
    return s;
}
static float S(float hz, float t) { return std::sin(2 * PI * hz * t); }

static void makeSounds() {
    float lp = 0, lp2 = 0, ph = 0;
    writeWav("footstep", synth(0.22f, [&](float t) {
        lp += (nrand() - lp) * 0.18f;
        return lp * 1.6f * std::exp(-t * 32) + S(62, t) * 0.8f * std::exp(-t * 26) + (S(520, t) + 0.6f * S(1370, t)) * 0.18f * std::exp(-t * 45);
    }));
    writeWav("bump", synth(0.4f, [&](float t) {
        lp += (nrand() - lp) * 0.1f;
        return S(52, t) * std::exp(-t * 14) + lp * 1.2f * std::exp(-t * 20) + (S(241, t) + 0.7f * S(613, t) + 0.4f * S(1187, t)) * 0.35f * std::exp(-t * 11);
    }));
    writeWav("click", synth(0.1f, [&](float t) { return S(1800 - 6000 * t, t) * std::exp(-t * 50) + S(3600, t) * 0.2f * std::exp(-t * 120); }));
    writeWav("light", synth(0.25f, [&](float t) {
        float sq = S(100, t) > 0 ? 1.0f : -1.0f;
        return sq * 0.35f * std::exp(-t * 12) + nrand() * 0.5f * std::exp(-t * 80) + S(2400, t) * 0.2f * std::exp(-t * 60);
    }));
    ph = 0;
    writeWav("interact_slide", synth(1.3f, [&](float t) {
        float hp = nrand(); lp += (hp - lp) * 0.35f; lp2 += (lp - lp2) * 0.35f;
        float env = std::min(t / 0.08f, 1.0f) * std::exp(-t * 1.6f);
        ph += 2 * PI * (85 + 6 * S(7, t)) / RATE;
        return (lp - lp2) * 2.5f * env + std::sin(ph) * 0.45f * env + (t < 0.05f ? nrand() * 0.6f : 0.0f);
    }));
    ph = 0;
    writeWav("interact_spin", synth(1.6f, [&](float t) {
        float f = 70 + 320 * std::min(t / 1.0f, 1.0f);
        ph += 2 * PI * f / RATE;
        float s = 0; for (int k = 1; k <= 6; k++) s += std::sin(ph * k) / k;
        float env = std::min(t / 0.1f, 1.0f) * (t > 1.2f ? std::max(0.0f, 1 - (t - 1.2f) / 0.4f) : 1.0f);
        return s * 0.5f * env * (0.8f + 0.2f * S(13, t));
    }));
    ph = 0;
    writeWav("interact_pulse", synth(1.5f, [&](float t) {
        ph += 2 * PI * (110 + 40 * S(3, t)) / RATE;
        float env = std::min(t / 0.05f, 1.0f) * std::exp(-t * 1.4f);
        float puls = 0.6f + 0.4f * S(6, t);
        return (std::sin(ph) + 0.5f * std::sin(ph * 2.01f) + 0.25f * std::sin(ph * 3.02f)) * env * puls;
    }));
    writeWav("interact_alarm", synth(1.4f, [&](float t) {
        float f = (int)(t / 0.175f) % 2 ? 660.0f : 880.0f;
        float s = S(f, t); s = s > 0 ? std::min(s * 3, 1.0f) : std::max(s * 3, -1.0f);
        return s * 0.6f * std::min(t / 0.02f, 1.0f) * (t > 1.25f ? std::max(0.0f, 1 - (t - 1.25f) / 0.15f) : 1.0f);
    }));
    lp = 0;
    writeWav("scene", synth(1.2f, [&](float t) {
        float a = 0.02f + 0.3f * std::sin(PI * t / 1.2f);
        lp += (nrand() - lp) * a;
        return lp * 1.5f * std::sin(PI * t / 1.2f) + S(420 - 250 * t, t) * 0.25f * std::exp(-t * 2);
    }));
    lp = 0; lp2 = 0;
    writeWav("horror_sting", synth(3.0f, [&](float t) {
        float env = std::min(t / 0.05f, 1.0f) * std::exp(-t * 0.9f);
        float drone = S(55, t) + S(58.27f, t) + 0.7f * S(77.78f, t) + 0.5f * S(116.5f, t) + 0.3f * S(164.8f, t);
        lp += (nrand() - lp) * 0.5f; lp2 += (lp - lp2) * 0.5f;
        float scrape = (lp - lp2) * 3.0f * (0.5f + 0.5f * S(9, t)) * std::exp(-t * 1.5f);
        float hb = 0;
        for (float tb : {0.4f, 0.65f, 1.5f, 1.75f}) if (t > tb) hb += S(48, t - tb) * std::exp(-(t - tb) * 18);
        return drone * 0.25f * env + scrape + hb * 1.2f;
    }));
    lp = 0; lp2 = 0;
    writeWav("horror_loop", synthLoop(8.0f, 0.5f, [&](float t) {
        float drone = S(41.25f, t) + S(43.625f, t) + 0.5f * S(82.5f, t) + 0.25f * S(123.75f, t) * (0.5f + 0.5f * S(0.25f, t));
        lp += (nrand() - lp) * 0.05f; lp2 += (lp - lp2) * 0.6f;
        float whisper = (lp - lp2 * 0.5f) * (0.4f + 0.6f * std::max(0.0f, S(0.375f, t)));
        float hb = 0; float tm = std::fmod(t, 2.0f);
        for (float tb : {0.2f, 0.45f}) if (tm > tb) hb += S(45, tm - tb) * std::exp(-(tm - tb) * 16);
        return drone * 0.3f + whisper * 0.9f + hb * 0.9f;
    }));
    lp = 0;
    writeWav("ambient", synthLoop(8.0f, 0.5f, [&](float t) {
        lp += (nrand() - lp) * 0.04f;
        return S(50, t) * 0.35f + S(100, t) * 0.18f + S(150, t) * 0.05f + lp * 1.6f * (0.7f + 0.3f * S(0.125f, t)) + S(1000.0f, t) * 0.005f;
    }));
}

// =====================================================================================
int main(int argc, char** argv) {
    if (argc > 1) OUT = argv[1];
    _mkdir(OUT.c_str());
    _mkdir((OUT + "/models").c_str());
    _mkdir((OUT + "/textures").c_str());
    _mkdir((OUT + "/sounds").c_str());

    printf("Generating textures...\n");
    saveBMP("wall_panel", tWallPanel());
    saveBMP("floor_plate", tFloorPlate());
    saveBMP("reactor_floor", tReactorFloor());
    saveBMP("ceiling", tCeiling());
    saveBMP("reactor_wall", tReactorWall());
    saveBMP("metal_dark", tBrushed(C(0.22f, 0.23f, 0.25f), 301));
    saveBMP("metal_light", tBrushed(C(0.62f, 0.63f, 0.65f), 311));
    saveBMP("hazard", tHazard());
    saveBMP("screen", tScreen(false));
    saveBMP("screen_red", tScreen(true));
    saveBMP("glass", tGlass());
    saveBMP("rust", tRust());
    saveBMP("copper", tCopper());
    saveBMP("suit", tSuit());
    saveBMP("visor", tVisor());
    saveBMP("crate", tCrate());
    saveBMP("fabric", tFabric());
    saveBMP("rubber", tRubber());
    saveBMP("light_panel", tLightPanel());
    saveBMP("server", tServer());
    saveBMP("energy", tEnergy());
    saveBMP("starfield", tStarfield());
    saveBMP("grate", tGrate());
    saveBMP("warning_sign", tWarningSign());
    saveBMP("keyboard", tKeyboard());
    saveBMP("paint", tPaint());
    saveBMP("glow", tGlow());

    printf("Generating models...\n");
    defineMaterials();
    struct Def { const char* name; void (*fn)(Mesh&); };
    Def defs[] = {
        {"astronaut", mAstronaut},
        {"cryo_bay_room", mCryoBay}, {"cryo_pod", mCryoPod}, {"lab_console", mLabConsole}, {"centrifuge", mCentrifuge},
        {"research_table", mResearchTable}, {"server_rack", mServerRack}, {"lab_chair", mLabChair}, {"wall_terminal", mWallTerminal},
        {"supply_crates", mSupplyCrates}, {"overhead_lamp", mOverheadLamp}, {"emergency_beacon", mEmergencyBeacon},
        {"hanging_cables", mHangingCables}, {"bay_hatch", mBayHatch},
        {"reactor_room", mReactorRoom}, {"reactor_core", mReactorCore}, {"safety_railing", mSafetyRailing}, {"energy_core", mEnergyCore},
        {"turbine_rotor", mTurbineRotor}, {"turbine_housing", mTurbineHousing}, {"blast_door", mBlastDoor}, {"control_desk", mControlDesk},
        {"coolant_pipes", mCoolantPipes}, {"power_cabinet", mPowerCabinet}, {"gas_tanks", mGasTanks}, {"alarm_siren", mAlarmSiren},
        {"floodlight", mFloodlight}, {"warning_sign", mWarningSign}, {"tool_cart", mToolCart},
    };
    for (auto& d : defs) { Mesh m; d.fn(m); writeModel(d.name, m); }

    printf("Generating sounds...\n");
    makeSounds();
    printf("Done.\n");
    return 0;
}
