// The HUD: 2D rectangles and text drawn on top of the 3D world.
//
// Text works like this: at start-up we use Windows (GDI) to draw every character once into an
// image called a "font atlas" (16 characters per row). To draw text later, we draw one small
// rectangle per character that shows the right piece of that image.
//
// Everything drawn during a frame is collected in 'verts' and sent to the GPU in one go in end().
#include "hud.h"
#include <cstdint>
#include <cstring>

static const int FIRST_CHAR = 32;        // ' ' (space), the first printable character
static const int LAST_CHAR = 127;
static const int CHARS_PER_ROW = 16;

// Draws all characters into a 512x256 image with Windows GDI and returns how bright each pixel is.
static std::vector<uint8_t> drawFontAtlas(int atlasWidth, int atlasHeight, float cellWidth, float cellHeight,
                                          float& characterAdvance) {
    // an off-screen image we can draw into
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = atlasWidth;
    info.bmiHeader.biHeight = -atlasHeight;   // negative = rows go from top to bottom
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

    // a bold monospace font (every character has the same width)
    HFONT font = CreateFontA(-28, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
    HGDIOBJ oldFont = SelectObject(dc, font);

    memset(bits, 0, atlasWidth * atlasHeight * 4);   // start with a black image
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));            // white text

    SIZE letterSize;
    GetTextExtentPoint32A(dc, "M", 1, &letterSize);
    characterAdvance = (float)letterSize.cx;         // how far to move right after each character

    for (int c = FIRST_CHAR; c <= LAST_CHAR; c++) {
        int i = c - FIRST_CHAR;
        int column = i % CHARS_PER_ROW;
        int row = i / CHARS_PER_ROW;
        char character = (char)c;
        TextOutA(dc, (int)(column * cellWidth) + 2, (int)(row * cellHeight) + 2, &character, 1);
    }
    GdiFlush();

    // keep one brightness value per pixel (the green channel; the text is white so all channels match)
    std::vector<uint8_t> brightness(atlasWidth * atlasHeight);
    const uint8_t* pixels = (const uint8_t*)bits;
    for (int i = 0; i < atlasWidth * atlasHeight; i++) {
        brightness[i] = pixels[i * 4 + 1];
    }

    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteObject(font);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return brightness;
}

bool Hud::init(const std::string& shaderDir, std::string& err) {
    if (!shader.load(shaderDir + "hud.vert", shaderDir + "hud.frag", err)) return false;

    std::vector<uint8_t> atlas = drawFontAtlas(ATLAS_W, ATLAS_H, cellW, cellH, advance);

    // upload the font atlas as a one-channel texture
    glGenTextures(1, &fontTex);
    glBindTexture(GL_TEXTURE_2D, fontTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, ATLAS_W, ATLAS_H, 0, GL_RED, GL_UNSIGNED_BYTE, atlas.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // one HUD vertex = 8 floats: x y (screen position), u v (atlas position), r g b a (colour)
    int stride = 8 * sizeof(float);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)(4 * sizeof(float)));
    glBindVertexArray(0);
    return true;
}

// Starts a new frame of HUD drawing.
void Hud::begin(int w, int h) {
    width = w;
    height = h;
    verts.clear();
}

// Adds one rectangle (two triangles) from (x0,y0) to (x1,y1).
// u/v say which part of the font atlas to show; -1 means "no texture, solid colour".
void Hud::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, vec3 c, float a) {
    float corners[4][4] = {
        {x0, y0, u0, v0},   // top left
        {x1, y0, u1, v0},   // top right
        {x1, y1, u1, v1},   // bottom right
        {x0, y1, u0, v1},   // bottom left
    };
    int triangleOrder[6] = {0, 1, 2, 0, 2, 3};

    for (int i = 0; i < 6; i++) {
        const float* corner = corners[triangleOrder[i]];
        float vertex[8] = {corner[0], corner[1], corner[2], corner[3], c.x, c.y, c.z, a};
        verts.insert(verts.end(), vertex, vertex + 8);
    }
}

// A filled rectangle.
void Hud::rect(Rect r, vec3 c, float a) {
    quad(r.x, r.y, r.x + r.w, r.y + r.h, -1, -1, -1, -1, c, a);
}

// A rectangle outline with the given border thickness.
void Hud::frame(Rect r, vec3 c, float a, float thickness) {
    float t = thickness;
    rect({r.x, r.y, r.w, t}, c, a);                       // top
    rect({r.x, r.y + r.h - t, r.w, t}, c, a);             // bottom
    rect({r.x, r.y + t, t, r.h - 2 * t}, c, a);           // left
    rect({r.x + r.w - t, r.y + t, t, r.h - 2 * t}, c, a); // right
}

// Width in pixels of a piece of text (all characters have the same width).
float Hud::textWidth(const std::string& s, float size) const {
    float scale = size / cellH;
    return s.size() * advance * scale;
}

void Hud::text(float x, float y, const std::string& s, float size, vec3 c, float a) {
    float scale = size / cellH;
    float charWidth = cellW * scale;
    float charHeight = cellH * scale;

    for (unsigned char ch : s) {
        bool printable = ch >= FIRST_CHAR && ch <= LAST_CHAR && ch != ' ';
        if (printable) {
            // where this character is in the font atlas (0..1 texture coordinates)
            int i = ch - FIRST_CHAR;
            int column = i % CHARS_PER_ROW;
            int row = i / CHARS_PER_ROW;
            float u0 = column * cellW / ATLAS_W;
            float v0 = row * cellH / ATLAS_H;
            float u1 = (column + 1) * cellW / ATLAS_W;
            float v1 = (row + 1) * cellH / ATLAS_H;

            // a black shadow slightly down and to the right, then the character itself
            quad(x + 2, y + 2, x + 2 + charWidth, y + 2 + charHeight, u0, v0, u1, v1, vec3(0, 0, 0), a * 0.8f);
            quad(x, y, x + charWidth, y + charHeight, u0, v0, u1, v1, c, a);
        }
        x += advance * scale;
    }
}

// Draws everything collected since begin().
void Hud::end() {
    if (verts.empty()) return;

    // the HUD is drawn on top of everything, with transparency
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    shader.use();
    shader.set("uProj", ortho(0, (float)width, (float)height, 0, -1, 1));   // (0,0) = top left of the window
    shader.set("uFont", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(verts.size() / 8));
    glBindVertexArray(0);

    // back to the settings used for the 3D world
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}
