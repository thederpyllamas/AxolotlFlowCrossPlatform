#pragma once

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {

template <typename T>
inline T clampVal(T v, T lo, T hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}

    Vec2 operator+(const Vec2& o) const { return Vec2(x + o.x, y + o.y); }
    Vec2 operator-(const Vec2& o) const { return Vec2(x - o.x, y - o.y); }
    Vec2 operator*(float s) const { return Vec2(x * s, y * s); }
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }

    float lengthSq() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(lengthSq()); }

    Vec3 normalized() const {
        float len = length();
        return len > 1e-6f ? Vec3(x / len, y / len, z / len) : Vec3(0.0f, 1.0f, 0.0f);
    }

    static float dot(const Vec3& a, const Vec3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static Vec3 cross(const Vec3& a, const Vec3& b) {
        return Vec3(
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        );
    }
};

struct RectF {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    RectF() = default;
    RectF(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}
    void set(float x_, float y_, float w_, float h_) { x = x_; y = y_; w = w_; h = h_; }
    bool contains(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

struct Mat4 {
    float m[16];

    Mat4() { setIdentity(); }

    void setIdentity() {
        std::memset(m, 0, sizeof(m));
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }

    static Mat4 identity() {
        return Mat4();
    }

    static Mat4 translation(float tx, float ty, float tz) {
        Mat4 r;
        r.m[12] = tx;
        r.m[13] = ty;
        r.m[14] = tz;
        return r;
    }

    static Mat4 scaling(float sx, float sy, float sz) {
        Mat4 r;
        r.m[0] = sx;
        r.m[5] = sy;
        r.m[10] = sz;
        return r;
    }

    static Mat4 rotationY(float rad) {
        Mat4 r;
        float c = std::cos(rad);
        float s = std::sin(rad);
        r.m[0] = c;
        r.m[2] = -s;
        r.m[8] = s;
        r.m[10] = c;
        return r;
    }

    static Mat4 rotationZ(float rad) {
        Mat4 r;
        float c = std::cos(rad);
        float s = std::sin(rad);
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }

    static Mat4 ortho(float left, float right, float bottom, float top, float nearVal, float farVal) {
        Mat4 r;
        float rl = right - left;
        float tb = top - bottom;
        float fn = farVal - nearVal;
        r.m[0] = 2.0f / rl;
        r.m[5] = 2.0f / tb;
        r.m[10] = -2.0f / fn;
        r.m[12] = -(right + left) / rl;
        r.m[13] = -(top + bottom) / tb;
        r.m[14] = -(farVal + nearVal) / fn;
        return r;
    }

    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f = (center - eye).normalized();
        Vec3 s = Vec3::cross(f, up).normalized();
        Vec3 u = Vec3::cross(s, f);

        Mat4 r;
        r.m[0] = s.x;  r.m[4] = s.y;  r.m[8] = s.z;   r.m[12] = -Vec3::dot(s, eye);
        r.m[1] = u.x;  r.m[5] = u.y;  r.m[9] = u.z;   r.m[13] = -Vec3::dot(u, eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = Vec3::dot(f, eye);
        r.m[3] = 0.0f; r.m[7] = 0.0f; r.m[11] = 0.0f; r.m[15] = 1.0f;
        return r;
    }

    Mat4 operator*(const Mat4& b) const {
        Mat4 out;
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                out.m[col * 4 + row] =
                    m[0 * 4 + row] * b.m[col * 4 + 0] +
                    m[1 * 4 + row] * b.m[col * 4 + 1] +
                    m[2 * 4 + row] * b.m[col * 4 + 2] +
                    m[3 * 4 + row] * b.m[col * 4 + 3];
            }
        }
        return out;
    }

    Vec3 transformPoint(const Vec3& v) const {
        float w = m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15];
        float invW = (std::fabs(w) > 1e-6f) ? (1.0f / w) : 1.0f;
        return Vec3(
            (m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12]) * invW,
            (m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13]) * invW,
            (m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]) * invW
        );
    }

    bool invert(Mat4& outInv) const {
        float inv[16];
        const float* a = m;

        inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] +
                 a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
        inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] -
                 a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
        inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] +
                 a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
        inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] -
                  a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];

        inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] -
                 a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
        inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] +
                 a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
        inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] -
                 a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
        inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] +
                  a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];

        inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] +
                 a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
        inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] -
                 a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
        inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] +
                  a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
        inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] -
                  a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];

        inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] -
                 a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
        inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] +
                 a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
        inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] -
                  a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
        inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] +
                  a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];

        float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
        if (std::fabs(det) < 1e-8f) return false;
        float invDet = 1.0f / det;
        for (int i = 0; i < 16; ++i) outInv.m[i] = inv[i] * invDet;
        return true;
    }
};

struct OrthoCamera {
    float viewportWidth = 40.0f;
    float viewportHeight = 72.0f;
    float nearPlane = 1.0f;
    float farPlane = 300.0f;
    Vec3 position = Vec3(0.0f, 84.0f, 33.0f);
    Vec3 target = Vec3(0.0f, 0.0f, 11.0f);
    Vec3 up = Vec3(0.0f, 0.0f, -1.0f);
    Mat4 proj;
    Mat4 view;
    Mat4 combined;
    Mat4 invCombined;

    void update() {
        proj = Mat4::ortho(
            -viewportWidth * 0.5f, viewportWidth * 0.5f,
            -viewportHeight * 0.5f, viewportHeight * 0.5f,
            nearPlane, farPlane
        );
        view = Mat4::lookAt(position, target, up);
        combined = proj * view;
        combined.invert(invCombined);
    }

    // Screen coords have origin top-left (y down); returns GL screen coords (y up)
    Vec3 project(const Vec3& world, float screenW, float screenH) const {
        Vec3 ndc = combined.transformPoint(world);
        return Vec3(
            (ndc.x * 0.5f + 0.5f) * screenW,
            (ndc.y * 0.5f + 0.5f) * screenH,
            ndc.z * 0.5f + 0.5f
        );
    }

    void getPickRay(float screenX, float screenYTopDown, float screenW, float screenH,
                    Vec3& outOrigin, Vec3& outDir) const {
        float nx = (2.0f * screenX / std::max(1.0f, screenW)) - 1.0f;
        float ny = 1.0f - (2.0f * screenYTopDown / std::max(1.0f, screenH));
        Vec3 pNear = invCombined.transformPoint(Vec3(nx, ny, -1.0f));
        Vec3 pFar = invCombined.transformPoint(Vec3(nx, ny, 1.0f));
        outOrigin = pNear;
        outDir = (pFar - pNear).normalized();
    }
};

inline bool intersectRayHorizontalPlane(const Vec3& origin, const Vec3& dir, float planeY, Vec3& outHit) {
    if (std::fabs(dir.y) < 1e-6f) return false;
    float t = (planeY - origin.y) / dir.y;
    if (t < 0.0f) return false;
    outHit = origin + dir * t;
    return true;
}

inline float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline float wrapAngleDiff(float from, float to) {
    float diff = std::fmod(to - from + 3.14159265f, 6.28318530f);
    if (diff < 0.0f) diff += 6.28318530f;
    return diff - 3.14159265f;
}

}  // namespace axolotl
