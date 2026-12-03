#include "model.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <map>
#include <tuple>

// ------------------------------------------------------------------ textures
static GLuint uploadRGB(const uint8_t* rgb, int w, int h) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLfloat maxAniso = 0;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAniso);
    if (maxAniso > 1.0f) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, maxAniso < 8 ? maxAniso : 8);
    glGetError();   // ignore if anisotropic filtering is unsupported
    return id;
}

GLuint whiteTexture() {
    static GLuint id = 0;
    if (!id) { uint8_t px[3] = {255, 255, 255}; id = uploadRGB(px, 1, 1); }
    return id;
}

GLuint loadTextureBMP(const std::string& path) {
    static std::map<std::string, GLuint> cache;
    auto it = cache.find(path);
    if (it != cache.end()) return it->second;

    GLuint result = 0;
    FILE* f = fopen(path.c_str(), "rb");
    if (f) {
        uint8_t hd[54];
        if (fread(hd, 1, 54, f) == 54 && hd[0] == 'B' && hd[1] == 'M') {
            uint32_t offset; int32_t w, h; uint16_t bpp; uint32_t comp;
            memcpy(&offset, hd + 10, 4); memcpy(&w, hd + 18, 4); memcpy(&h, hd + 22, 4);
            memcpy(&bpp, hd + 28, 2); memcpy(&comp, hd + 30, 4);
            bool topDown = h < 0; if (topDown) h = -h;
            if ((bpp == 24 || bpp == 32) && (comp == 0 || comp == 3) && w > 0 && h > 0) {
                int bytes = bpp / 8, row = (w * bytes + 3) & ~3;
                std::vector<uint8_t> raw((size_t)row * h), rgb((size_t)w * h * 3);
                fseek(f, offset, SEEK_SET);
                if (fread(raw.data(), 1, raw.size(), f) == raw.size()) {
                    for (int y = 0; y < h; y++) {
                        int src = topDown ? (h - 1 - y) : y;   // GL wants the bottom row first
                        for (int x = 0; x < w; x++) {
                            const uint8_t* p = &raw[(size_t)src * row + x * bytes];
                            uint8_t* d = &rgb[((size_t)y * w + x) * 3];
                            d[0] = p[2]; d[1] = p[1]; d[2] = p[0];
                        }
                    }
                    result = uploadRGB(rgb.data(), w, h);
                }
            }
        }
        fclose(f);
    }
    if (!result) {
        OutputDebugStringA(("Texture not loaded: " + path + "\n").c_str());
        result = whiteTexture();
    }
    cache[path] = result;
    return result;
}

// ------------------------------------------------------------------ MTL
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static EmissiveKind kindFromName(const std::string& n) {
    if (n.rfind("light_panel", 0) == 0) return EMIT_CEILING_PANEL;
    if (n.rfind("lamp_point", 0) == 0) return EMIT_POINT_LAMP;
    if (n.rfind("lamp_spot", 0) == 0) return EMIT_SPOT_LAMP;
    return EMIT_STATIC;
}
static void loadMTL(const std::string& path, const std::string& dir, std::vector<Material>& mats) {
    std::ifstream in(path);
    if (!in) return;
    std::string line;
    Material* cur = nullptr;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tag; ss >> tag;
        if (tag == "newmtl") {
            Material m; ss >> m.name; m.kind = kindFromName(m.name);
            mats.push_back(m); cur = &mats.back();
        } else if (!cur) {
            continue;
        } else if (tag == "Kd") ss >> cur->Kd.x >> cur->Kd.y >> cur->Kd.z;
        else if (tag == "Ks") ss >> cur->Ks.x >> cur->Ks.y >> cur->Ks.z;
        else if (tag == "Ke") ss >> cur->Ke.x >> cur->Ke.y >> cur->Ke.z;
        else if (tag == "Ns") ss >> cur->Ns;
        else if (tag == "map_Kd") {
            std::string rest; std::getline(ss, rest); rest = trim(rest);
            size_t sp = rest.find_last_of(' ');               // skip options such as "-s 1 1 1"
            std::string file = sp == std::string::npos ? rest : rest.substr(sp + 1);
            for (auto& c : file) if (c == '\\') c = '/';
            cur->texture = loadTextureBMP(dir + file);
        }
    }
}

// ------------------------------------------------------------------ OBJ
static int fixIndex(int i, int count) { return i > 0 ? i - 1 : (i < 0 ? count + i : -1); }

bool loadOBJ(const std::string& path, Model& M, std::string& err) {
    std::ifstream in(path);
    if (!in) { err = "Cannot open " + path; return false; }
    std::string dir = path.substr(0, path.find_last_of("/\\") + 1);

    std::vector<vec3> P, N; std::vector<vec2> T;
    std::vector<float> verts;                                 // pos3 normal3 uv2
    std::map<std::tuple<int, int, int>, uint32_t> lookup;
    std::vector<std::vector<uint32_t>> perMat;
    std::map<std::string, int> matIndex;
    int cur = -1;
    vec3 bmin(1e9f), bmax(-1e9f);

    auto useMaterial = [&](const std::string& name) {
        auto it = matIndex.find(name);
        if (it != matIndex.end()) return it->second;
        int found = -1;
        for (size_t i = 0; i < M.materials.size(); i++) if (M.materials[i].name == name) found = (int)i;
        if (found < 0) { Material m; m.name = name; m.texture = whiteTexture(); M.materials.push_back(m); found = (int)M.materials.size() - 1; }
        matIndex[name] = found;
        if ((int)perMat.size() <= found) perMat.resize(found + 1);
        return found;
    };

    std::string line;
    while (std::getline(in, line)) {
        if (line.size() < 2 || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string tag; ss >> tag;
        if (tag == "v") { vec3 p; ss >> p.x >> p.y >> p.z; P.push_back(p); }
        else if (tag == "vt") { vec2 t; ss >> t.x >> t.y; T.push_back(t); }
        else if (tag == "vn") { vec3 n; ss >> n.x >> n.y >> n.z; N.push_back(n); }
        else if (tag == "mtllib") { std::string f; std::getline(ss, f); loadMTL(dir + trim(f), dir, M.materials); }
        else if (tag == "usemtl") { std::string n; ss >> n; cur = useMaterial(n); }
        else if (tag == "f") {
            if (cur < 0) cur = useMaterial("default");
            std::vector<std::tuple<int, int, int>> face;
            std::string tok;
            while (ss >> tok) {
                int vi = 0, ti = 0, ni = 0;
                size_t s1 = tok.find('/');
                vi = std::stoi(tok.substr(0, s1));
                if (s1 != std::string::npos) {
                    size_t s2 = tok.find('/', s1 + 1);
                    std::string a = tok.substr(s1 + 1, s2 == std::string::npos ? std::string::npos : s2 - s1 - 1);
                    if (!a.empty()) ti = std::stoi(a);
                    if (s2 != std::string::npos && s2 + 1 < tok.size()) ni = std::stoi(tok.substr(s2 + 1));
                }
                face.emplace_back(fixIndex(vi, (int)P.size()), fixIndex(ti, (int)T.size()), fixIndex(ni, (int)N.size()));
            }
            if (face.size() < 3) continue;
            // faces without normals get a flat normal
            bool needNormal = false;
            for (auto& c : face) if (std::get<2>(c) < 0) needNormal = true;
            if (needNormal) {
                vec3 a = P[std::get<0>(face[0])], b = P[std::get<0>(face[1])], c = P[std::get<0>(face[2])];
                N.push_back(normalize(cross(b - a, c - a)));
                for (auto& f : face) if (std::get<2>(f) < 0) std::get<2>(f) = (int)N.size() - 1;
            }
            std::vector<uint32_t> ids;
            for (auto& key : face) {
                auto it = lookup.find(key);
                if (it != lookup.end()) { ids.push_back(it->second); continue; }
                uint32_t id = (uint32_t)(verts.size() / 8);
                vec3 p = P[std::get<0>(key)];
                vec3 n = std::get<2>(key) >= 0 ? N[std::get<2>(key)] : vec3(0, 1, 0);
                vec2 t = std::get<1>(key) >= 0 ? T[std::get<1>(key)] : vec2{};
                float v[8] = {p.x, p.y, p.z, n.x, n.y, n.z, t.x, t.y};
                verts.insert(verts.end(), v, v + 8);
                lookup[key] = id; ids.push_back(id);
                bmin = vec3(std::fmin(bmin.x, p.x), std::fmin(bmin.y, p.y), std::fmin(bmin.z, p.z));
                bmax = vec3(std::fmax(bmax.x, p.x), std::fmax(bmax.y, p.y), std::fmax(bmax.z, p.z));
            }
            for (size_t i = 1; i + 1 < ids.size(); i++) {   // fan triangulation
                perMat[cur].push_back(ids[0]); perMat[cur].push_back(ids[i]); perMat[cur].push_back(ids[i + 1]);
            }
        }
    }
    if (verts.empty()) { err = "No geometry in " + path; return false; }

    std::vector<uint32_t> indices;
    for (size_t m = 0; m < perMat.size(); m++) {
        if (perMat[m].empty()) continue;
        M.parts.push_back({(int)indices.size(), (int)perMat[m].size(), (int)m});
        indices.insert(indices.end(), perMat[m].begin(), perMat[m].end());
    }
    for (auto& mat : M.materials) if (!mat.texture) mat.texture = whiteTexture();
    M.bmin = bmin; M.bmax = bmax;

    glGenVertexArrays(1, &M.vao);
    glGenBuffers(1, &M.vbo);
    glGenBuffers(1, &M.ebo);
    glBindVertexArray(M.vao);
    glBindBuffer(GL_ARRAY_BUFFER, M.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, M.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    return true;
}
