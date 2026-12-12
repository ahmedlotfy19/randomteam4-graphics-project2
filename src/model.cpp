// Loads models from .obj / .mtl files and textures from .bmp files, and uploads them to the GPU.
#include "model.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <map>

// =====================================================================================
//  TEXTURES
// =====================================================================================

// Sends an RGB image to the GPU and returns the OpenGL texture id.
static GLuint uploadTexture(const uint8_t* rgbPixels, int width, int height) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, rgbPixels);
    glGenerateMipmap(GL_TEXTURE_2D);   // smaller copies of the image for far-away surfaces

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // anisotropic filtering keeps floors sharp at low angles (if the GPU supports it)
    GLfloat maxAnisotropy = 0;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAnisotropy);
    if (maxAnisotropy > 1.0f) {
        float amount = maxAnisotropy < 8 ? maxAnisotropy : 8;
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, amount);
    }
    glGetError();   // clear the error in case anisotropic filtering is not supported
    return id;
}

// A 1x1 white texture, used for materials that have no image.
GLuint whiteTexture() {
    static GLuint id = 0;
    if (id == 0) {
        uint8_t whitePixel[3] = {255, 255, 255};
        id = uploadTexture(whitePixel, 1, 1);
    }
    return id;
}

// Reads a little-endian number from a byte array (BMP files store numbers this way).
static uint32_t readUint32(const uint8_t* bytes) {
    return bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}
static uint16_t readUint16(const uint8_t* bytes) {
    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}

// Reads a 24 or 32-bit .bmp file into RGB pixels (bottom row first, as OpenGL wants).
static bool readBMP(const std::string& path, std::vector<uint8_t>& rgb, int& width, int& height) {
    FILE* file = fopen(path.c_str(), "rb");
    if (!file) return false;

    uint8_t header[54];
    bool ok = fread(header, 1, 54, file) == 54 && header[0] == 'B' && header[1] == 'M';
    if (!ok) { fclose(file); return false; }

    uint32_t pixelStart = readUint32(header + 10);
    width = (int32_t)readUint32(header + 18);
    height = (int32_t)readUint32(header + 22);
    int bitsPerPixel = readUint16(header + 28);
    uint32_t compression = readUint32(header + 30);

    // a negative height means the rows are stored top to bottom
    bool topDown = height < 0;
    if (topDown) height = -height;

    bool supported = (bitsPerPixel == 24 || bitsPerPixel == 32) &&
                     (compression == 0 || compression == 3) && width > 0 && height > 0;
    if (!supported) { fclose(file); return false; }

    // each row in the file is padded to a multiple of 4 bytes
    int bytesPerPixel = bitsPerPixel / 8;
    int rowBytes = width * bytesPerPixel;
    while (rowBytes % 4 != 0) rowBytes++;

    std::vector<uint8_t> fileData((size_t)rowBytes * height);
    fseek(file, pixelStart, SEEK_SET);
    ok = fread(fileData.data(), 1, fileData.size(), file) == fileData.size();
    fclose(file);
    if (!ok) return false;

    rgb.resize((size_t)width * height * 3);
    for (int y = 0; y < height; y++) {
        int fileRow = topDown ? (height - 1 - y) : y;
        for (int x = 0; x < width; x++) {
            const uint8_t* source = &fileData[(size_t)fileRow * rowBytes + x * bytesPerPixel];
            uint8_t* dest = &rgb[((size_t)y * width + x) * 3];
            // BMP stores blue, green, red - we want red, green, blue
            dest[0] = source[2];
            dest[1] = source[1];
            dest[2] = source[0];
        }
    }
    return true;
}

// Loads a .bmp texture. Each file is only loaded once; later calls reuse it.
GLuint loadTextureBMP(const std::string& path) {
    static std::map<std::string, GLuint> alreadyLoaded;
    if (alreadyLoaded.count(path)) return alreadyLoaded[path];

    GLuint texture;
    std::vector<uint8_t> rgb;
    int width = 0, height = 0;
    if (readBMP(path, rgb, width, height)) {
        texture = uploadTexture(rgb.data(), width, height);
    } else {
        OutputDebugStringA(("Texture not loaded: " + path + "\n").c_str());
        texture = whiteTexture();
    }

    alreadyLoaded[path] = texture;
    return texture;
}

// =====================================================================================
//  MTL FILES (materials)
// =====================================================================================

// Removes spaces and line breaks from the start and the end of a string.
static std::string trim(const std::string& s) {
    size_t first = s.find_first_not_of(" \t\r\n");
    size_t last = s.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return s.substr(first, last - first + 1);
}

static bool startsWith(const std::string& text, const std::string& prefix) {
    return text.compare(0, prefix.size(), prefix) == 0;
}

// Some materials glow in a special way; we recognise them by the start of their name.
static EmissiveKind emissiveKindFromName(const std::string& name) {
    if (startsWith(name, "light_panel")) return EMIT_CEILING_PANEL;
    if (startsWith(name, "lamp_point")) return EMIT_POINT_LAMP;
    if (startsWith(name, "lamp_spot")) return EMIT_SPOT_LAMP;
    return EMIT_STATIC;
}

// Reads every material in a .mtl file and adds it to 'materials'.
static void loadMTL(const std::string& path, const std::string& folder, std::vector<Material>& materials) {
    std::ifstream in(path);
    if (!in) return;

    std::string line;
    Material* current = nullptr;   // the material we are reading right now

    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::string keyword;
        words >> keyword;

        if (keyword == "newmtl") {
            Material material;
            words >> material.name;
            material.kind = emissiveKindFromName(material.name);
            materials.push_back(material);
            current = &materials.back();
            continue;
        }
        if (current == nullptr) continue;   // no material started yet

        if (keyword == "Kd") words >> current->Kd.x >> current->Kd.y >> current->Kd.z;        // diffuse colour
        else if (keyword == "Ks") words >> current->Ks.x >> current->Ks.y >> current->Ks.z;   // specular colour
        else if (keyword == "Ke") words >> current->Ke.x >> current->Ke.y >> current->Ke.z;   // glow colour
        else if (keyword == "Ns") words >> current->Ns;                                       // shininess
        else if (keyword == "map_Kd") {
            // texture file name; it is the last word (options such as "-s 1 1 1" may come first)
            std::string rest;
            std::getline(words, rest);
            rest = trim(rest);
            size_t lastSpace = rest.find_last_of(' ');
            std::string file = (lastSpace == std::string::npos) ? rest : rest.substr(lastSpace + 1);
            for (char& c : file) {
                if (c == '\\') c = '/';
            }
            current->texture = loadTextureBMP(folder + file);
        }
    }
}

// =====================================================================================
//  OBJ FILES (geometry)
// =====================================================================================

// One corner of a face: which position, texture coordinate and normal it uses (-1 = none).
struct FaceCorner {
    int position = -1;
    int texCoord = -1;
    int normal = -1;
};

// OBJ indices start at 1, and negative indices count back from the end of the list.
// This turns them into normal 0-based indices (-1 means "not given").
static int toZeroBasedIndex(int objIndex, int listSize) {
    if (objIndex > 0) return objIndex - 1;
    if (objIndex < 0) return listSize + objIndex;
    return -1;
}

// A face corner is written as "v", "v/t", "v//n" or "v/t/n".
static void readCornerNumbers(const std::string& token, int& v, int& t, int& n) {
    const char* text = token.c_str();
    v = t = n = 0;
    if (sscanf(text, "%d/%d/%d", &v, &t, &n) == 3) return;
    v = t = n = 0;
    if (sscanf(text, "%d//%d", &v, &n) == 2) return;
    v = t = n = 0;
    if (sscanf(text, "%d/%d", &v, &t) == 2) return;
    v = t = n = 0;
    sscanf(text, "%d", &v);
}

// Everything collected while reading one .obj file.
struct ObjData {
    std::vector<vec3> positions, normals;
    std::vector<vec2> texCoords;

    std::vector<float> vertices;                       // 8 floats per vertex: position(3) normal(3) uv(2)
    std::map<std::string, uint32_t> vertexIndexOf;     // "pos/uv/normal" -> index, so shared corners are reused
    std::vector<std::vector<uint32_t>> trianglesPerMaterial;
    std::map<std::string, int> materialIndexOf;

    vec3 boxMin = vec3(1e9f), boxMax = vec3(-1e9f);
};

// Returns the index of the named material, creating a plain white one if it does not exist.
static int useMaterial(const std::string& name, Model& model, ObjData& data) {
    if (data.materialIndexOf.count(name)) return data.materialIndexOf[name];

    int found = -1;
    for (size_t i = 0; i < model.materials.size(); i++) {
        if (model.materials[i].name == name) found = (int)i;
    }
    if (found < 0) {
        Material material;
        material.name = name;
        material.texture = whiteTexture();
        model.materials.push_back(material);
        found = (int)model.materials.size() - 1;
    }

    data.materialIndexOf[name] = found;
    if ((int)data.trianglesPerMaterial.size() <= found) data.trianglesPerMaterial.resize(found + 1);
    return found;
}

// Returns the vertex index for a face corner, adding a new vertex if we have not seen it before.
static uint32_t getVertex(const FaceCorner& corner, ObjData& data) {
    std::string key = std::to_string(corner.position) + "/" + std::to_string(corner.texCoord) + "/" +
                      std::to_string(corner.normal);
    if (data.vertexIndexOf.count(key)) return data.vertexIndexOf[key];

    vec3 position = data.positions[corner.position];
    vec3 normal = vec3(0, 1, 0);
    if (corner.normal >= 0) normal = data.normals[corner.normal];
    vec2 uv;
    if (corner.texCoord >= 0) uv = data.texCoords[corner.texCoord];

    uint32_t index = (uint32_t)(data.vertices.size() / 8);
    float vertex[8] = {position.x, position.y, position.z, normal.x, normal.y, normal.z, uv.x, uv.y};
    data.vertices.insert(data.vertices.end(), vertex, vertex + 8);
    data.vertexIndexOf[key] = index;

    // grow the bounding box to include this point
    data.boxMin = vec3(std::fmin(data.boxMin.x, position.x), std::fmin(data.boxMin.y, position.y), std::fmin(data.boxMin.z, position.z));
    data.boxMax = vec3(std::fmax(data.boxMax.x, position.x), std::fmax(data.boxMax.y, position.y), std::fmax(data.boxMax.z, position.z));
    return index;
}

// Reads one "f ..." line and stores it as triangles.
static void readFace(std::istringstream& words, int material, ObjData& data) {
    std::vector<FaceCorner> corners;
    std::string token;
    while (words >> token) {
        int v, t, n;
        readCornerNumbers(token, v, t, n);
        FaceCorner corner;
        corner.position = toZeroBasedIndex(v, (int)data.positions.size());
        corner.texCoord = toZeroBasedIndex(t, (int)data.texCoords.size());
        corner.normal = toZeroBasedIndex(n, (int)data.normals.size());
        corners.push_back(corner);
    }
    if (corners.size() < 3) return;   // not a real face

    // a face without normals gets one flat normal, worked out from its first three corners
    bool missingNormal = false;
    for (const FaceCorner& c : corners) {
        if (c.normal < 0) missingNormal = true;
    }
    if (missingNormal) {
        vec3 a = data.positions[corners[0].position];
        vec3 b = data.positions[corners[1].position];
        vec3 c = data.positions[corners[2].position];
        data.normals.push_back(normalize(cross(b - a, c - a)));
        for (FaceCorner& corner : corners) {
            if (corner.normal < 0) corner.normal = (int)data.normals.size() - 1;
        }
    }

    std::vector<uint32_t> ids;
    for (const FaceCorner& corner : corners) ids.push_back(getVertex(corner, data));

    // split the face into triangles that all share the first corner (a "fan")
    std::vector<uint32_t>& triangles = data.trianglesPerMaterial[material];
    for (size_t i = 1; i + 1 < ids.size(); i++) {
        triangles.push_back(ids[0]);
        triangles.push_back(ids[i]);
        triangles.push_back(ids[i + 1]);
    }
}

// Copies the finished vertices and triangles to the GPU.
static void uploadModel(Model& model, const ObjData& data, const std::vector<uint32_t>& indices) {
    glGenVertexArrays(1, &model.vao);
    glGenBuffers(1, &model.vbo);
    glGenBuffers(1, &model.ebo);

    glBindVertexArray(model.vao);
    glBindBuffer(GL_ARRAY_BUFFER, model.vbo);
    glBufferData(GL_ARRAY_BUFFER, data.vertices.size() * sizeof(float), data.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, model.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

    // tell the shader how one vertex is laid out (8 floats)
    int stride = 8 * sizeof(float);
    glEnableVertexAttribArray(0);   // position: floats 0-2
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glEnableVertexAttribArray(1);   // normal:   floats 3-5
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);   // texture coordinate: floats 6-7
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
}

bool loadOBJ(const std::string& path, Model& model, std::string& err) {
    std::ifstream in(path);
    if (!in) {
        err = "Cannot open " + path;
        return false;
    }
    std::string folder = path.substr(0, path.find_last_of("/\\") + 1);

    ObjData data;
    int currentMaterial = -1;
    std::string line;

    while (std::getline(in, line)) {
        if (line.size() < 2 || line[0] == '#') continue;   // empty line or comment

        std::istringstream words(line);
        std::string keyword;
        words >> keyword;

        if (keyword == "v") {            // position
            vec3 p;
            words >> p.x >> p.y >> p.z;
            data.positions.push_back(p);
        } else if (keyword == "vt") {    // texture coordinate
            vec2 t;
            words >> t.x >> t.y;
            data.texCoords.push_back(t);
        } else if (keyword == "vn") {    // normal
            vec3 n;
            words >> n.x >> n.y >> n.z;
            data.normals.push_back(n);
        } else if (keyword == "mtllib") {
            std::string file;
            std::getline(words, file);
            loadMTL(folder + trim(file), folder, model.materials);
        } else if (keyword == "usemtl") {
            std::string name;
            words >> name;
            currentMaterial = useMaterial(name, model, data);
        } else if (keyword == "f") {     // face
            if (currentMaterial < 0) currentMaterial = useMaterial("default", model, data);
            readFace(words, currentMaterial, data);
        }
    }

    if (data.vertices.empty()) {
        err = "No geometry in " + path;
        return false;
    }

    // put all triangles in one list, grouped by material; each group becomes one "part"
    std::vector<uint32_t> indices;
    for (size_t m = 0; m < data.trianglesPerMaterial.size(); m++) {
        const std::vector<uint32_t>& triangles = data.trianglesPerMaterial[m];
        if (triangles.empty()) continue;

        SubMesh part;
        part.firstIndex = (int)indices.size();
        part.indexCount = (int)triangles.size();
        part.material = (int)m;
        model.parts.push_back(part);

        indices.insert(indices.end(), triangles.begin(), triangles.end());
    }

    for (Material& material : model.materials) {
        if (material.texture == 0) material.texture = whiteTexture();
    }
    model.bmin = data.boxMin;
    model.bmax = data.boxMax;

    uploadModel(model, data, indices);
    return true;
}
