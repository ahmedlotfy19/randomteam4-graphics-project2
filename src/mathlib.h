// A small vector / matrix library.
//
// Matrices are stored "column-major": the 16 numbers are stored one column after another.
// This is the same layout OpenGL expects, so a mat4 can be sent straight to a shader.
//
//   index layout of mat4::m          meaning
//   [ 0  4  8 12 ]                   [ Xx Yx Zx Tx ]   X, Y, Z = the three axes
//   [ 1  5  9 13 ]                   [ Xy Yy Zy Ty ]   T       = the translation
//   [ 2  6 10 14 ]                   [ Xz Yz Zz Tz ]
//   [ 3  7 11 15 ]                   [ 0  0  0  1  ]
#pragma once
#include <cmath>

static const float PI = 3.14159265358979f;

// ------------------------------------------------------------------ simple number helpers

// Converts an angle from degrees to radians.
inline float radians(float degrees) {
    return degrees * PI / 180.0f;
}

// Keeps a value between a minimum and a maximum.
inline float clampf(float value, float minValue, float maxValue) {
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

// Linear interpolation: returns a when t = 0, b when t = 1, and a blend in between.
inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

// Like lerp's t, but starts and ends slowly (an "ease in / ease out" curve from 0 to 1).
inline float smoothstepf(float t) {
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}

// ------------------------------------------------------------------ vectors

struct vec2 {
    float x = 0, y = 0;
};

struct vec3 {
    float x = 0, y = 0, z = 0;

    vec3() {}
    explicit vec3(float v) : x(v), y(v), z(v) {}             // all three components set to v
    vec3(float a, float b, float c) : x(a), y(b), z(c) {}
};

inline vec3 operator+(vec3 a, vec3 b) { return vec3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline vec3 operator-(vec3 a, vec3 b) { return vec3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline vec3 operator-(vec3 a) { return vec3(-a.x, -a.y, -a.z); }
inline vec3 operator*(vec3 a, float s) { return vec3(a.x * s, a.y * s, a.z * s); }
inline vec3 operator*(float s, vec3 a) { return a * s; }
inline vec3 operator*(vec3 a, vec3 b) { return vec3(a.x * b.x, a.y * b.y, a.z * b.z); }   // per component
inline vec3& operator+=(vec3& a, vec3 b) { a = a + b; return a; }
inline vec3& operator-=(vec3& a, vec3 b) { a = a - b; return a; }

// Dot product: how much two directions point the same way.
inline float dot(vec3 a, vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// Cross product: a vector perpendicular to both a and b.
inline vec3 cross(vec3 a, vec3 b) {
    return vec3(a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x);
}

// Length (size) of a vector.
inline float length(vec3 a) {
    return std::sqrt(dot(a, a));
}

// Returns a vector with the same direction but a length of 1.
inline vec3 normalize(vec3 a) {
    float len = length(a);
    if (len <= 1e-8f) return vec3(0, 0, 0);   // too small to have a direction
    return a * (1.0f / len);
}

// Blends two vectors: a when t = 0, b when t = 1.
inline vec3 mix(vec3 a, vec3 b, float t) {
    return a + (b - a) * t;
}

// ------------------------------------------------------------------ 4x4 matrices

struct mat4 {
    float m[16];

    // A new matrix starts as the identity matrix (1 on the diagonal, 0 everywhere else).
    mat4() {
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[0] = 1.0f;
        m[5] = 1.0f;
        m[10] = 1.0f;
        m[15] = 1.0f;
    }

    // Reads the number at a given row and column.
    float at(int row, int col) const { return m[col * 4 + row]; }
};

// Matrix multiplication: the result applies b first, then a.
inline mat4 operator*(const mat4& a, const mat4& b) {
    mat4 result;
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            float sum = 0;
            for (int k = 0; k < 4; k++) {
                sum += a.at(row, k) * b.at(k, col);
            }
            result.m[col * 4 + row] = sum;
        }
    }
    return result;
}

// Moves, rotates and scales a point with the matrix (includes the translation).
inline vec3 transformPoint(const mat4& a, vec3 p) {
    float x = a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12];
    float y = a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13];
    float z = a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14];
    return vec3(x, y, z);
}

// Rotates and scales a direction with the matrix (a direction ignores the translation).
inline vec3 transformDir(const mat4& a, vec3 d) {
    float x = a.m[0] * d.x + a.m[4] * d.y + a.m[8] * d.z;
    float y = a.m[1] * d.x + a.m[5] * d.y + a.m[9] * d.z;
    float z = a.m[2] * d.x + a.m[6] * d.y + a.m[10] * d.z;
    return vec3(x, y, z);
}

// A matrix that moves things by t.
inline mat4 translate(vec3 t) {
    mat4 r;
    r.m[12] = t.x;
    r.m[13] = t.y;
    r.m[14] = t.z;
    return r;
}

// A matrix that stretches things by s along each axis.
inline mat4 scale(vec3 s) {
    mat4 r;
    r.m[0] = s.x;
    r.m[5] = s.y;
    r.m[10] = s.z;
    return r;
}

// Rotation around the X axis (angle in radians).
inline mat4 rotateX(float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    mat4 r;
    r.m[5] = c;   r.m[9] = -s;
    r.m[6] = s;   r.m[10] = c;
    return r;
}

// Rotation around the Y axis (the vertical axis, angle in radians).
inline mat4 rotateY(float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    mat4 r;
    r.m[0] = c;   r.m[8] = s;
    r.m[2] = -s;  r.m[10] = c;
    return r;
}

// Rotation around the Z axis (angle in radians).
inline mat4 rotateZ(float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    mat4 r;
    r.m[0] = c;   r.m[4] = -s;
    r.m[1] = s;   r.m[5] = c;
    return r;
}

// 3D projection: things further away look smaller.
//   fovY   = vertical field of view in radians
//   aspect = window width / height
//   nearZ, farZ = closest and furthest visible distance
inline mat4 perspective(float fovY, float aspect, float nearZ, float farZ) {
    float focal = 1.0f / std::tan(fovY / 2);
    mat4 r;
    r.m[0] = focal / aspect;
    r.m[5] = focal;
    r.m[10] = (farZ + nearZ) / (nearZ - farZ);
    r.m[11] = -1;
    r.m[14] = 2 * farZ * nearZ / (nearZ - farZ);
    r.m[15] = 0;
    return r;
}

// 2D projection with no perspective, used for the on-screen HUD.
inline mat4 ortho(float left, float right, float bottom, float top, float nearZ, float farZ) {
    mat4 r;
    r.m[0] = 2 / (right - left);
    r.m[5] = 2 / (top - bottom);
    r.m[10] = -2 / (farZ - nearZ);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom) / (top - bottom);
    r.m[14] = -(farZ + nearZ) / (farZ - nearZ);
    return r;
}

// The camera ("view") matrix: a camera at 'eye' looking at 'center'.
inline mat4 lookAt(vec3 eye, vec3 center, vec3 up) {
    vec3 forward = normalize(center - eye);
    vec3 right = normalize(cross(forward, up));
    vec3 realUp = cross(right, forward);

    mat4 r;
    r.m[0] = right.x;     r.m[4] = right.y;     r.m[8] = right.z;
    r.m[1] = realUp.x;    r.m[5] = realUp.y;    r.m[9] = realUp.z;
    r.m[2] = -forward.x;  r.m[6] = -forward.y;  r.m[10] = -forward.z;
    r.m[12] = -dot(right, eye);
    r.m[13] = -dot(realUp, eye);
    r.m[14] = dot(forward, eye);
    return r;
}
