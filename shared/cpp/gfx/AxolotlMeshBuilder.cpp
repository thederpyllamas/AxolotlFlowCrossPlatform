#include "AxolotlMeshBuilder.hpp"

#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr float kPiMesh = 3.1415926535f;

inline float packRgbaFloat(float r, float g, float b, float a) {
    uint32_t ri = static_cast<uint32_t>(clampf(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = static_cast<uint32_t>(clampf(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = static_cast<uint32_t>(clampf(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t ai = static_cast<uint32_t>(clampf(a, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t abgr = (ai << 24) | (bi << 16) | (gi << 8) | ri;
    float out = 0.0f;
    std::memcpy(&out, &abgr, sizeof(float));
    return out;
}

inline Vec3 transformNorm(const Mat4& m, const Vec3& n) {
    Vec3 r(
        m.m[0] * n.x + m.m[4] * n.y + m.m[8] * n.z,
        m.m[1] * n.x + m.m[5] * n.y + m.m[9] * n.z,
        m.m[2] * n.x + m.m[6] * n.y + m.m[10] * n.z
    );
    return r.normalized();
}

void appendQuad(StaticMeshData& out, const Mat4& xform,
                const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3,
                const Vec3& normal, float packedCol) {
    uint16_t base = static_cast<uint16_t>(out.vertices.size() / 7);
    Vec3 n = transformNorm(xform, normal);
    auto pushV = [&](const Vec3& lp) {
        Vec3 wp = xform.transformPoint(lp);
        out.vertices.push_back(wp.x);
        out.vertices.push_back(wp.y);
        out.vertices.push_back(wp.z);
        out.vertices.push_back(n.x);
        out.vertices.push_back(n.y);
        out.vertices.push_back(n.z);
        out.vertices.push_back(packedCol);
    };
    pushV(p0);
    pushV(p1);
    pushV(p2);
    pushV(p3);
    out.indices.push_back(base);
    out.indices.push_back(base + 1);
    out.indices.push_back(base + 2);
    out.indices.push_back(base);
    out.indices.push_back(base + 2);
    out.indices.push_back(base + 3);
}

void appendTriangle(StaticMeshData& out, const Mat4& xform,
                    const Vec3& p0, const Vec3& p1, const Vec3& p2,
                    const Vec3& normal, float packedCol) {
    uint16_t base = static_cast<uint16_t>(out.vertices.size() / 7);
    Vec3 n = transformNorm(xform, normal);
    auto pushV = [&](const Vec3& lp) {
        Vec3 wp = xform.transformPoint(lp);
        out.vertices.push_back(wp.x);
        out.vertices.push_back(wp.y);
        out.vertices.push_back(wp.z);
        out.vertices.push_back(n.x);
        out.vertices.push_back(n.y);
        out.vertices.push_back(n.z);
        out.vertices.push_back(packedCol);
    };
    pushV(p0);
    pushV(p1);
    pushV(p2);
    out.indices.push_back(base);
    out.indices.push_back(base + 1);
    out.indices.push_back(base + 2);
}

void appendPyramid(StaticMeshData& out, const Mat4& xform,
                   float baseWidth, float baseHeight, float length,
                   float r, float g, float b, float tintW) {
    float hw = baseWidth * 0.5f;
    float hh = baseHeight * 0.5f;
    float col = packRgbaFloat(r, g, b, tintW);

    Vec3 tl(-hw, hh, 0.0f);
    Vec3 tr(hw, hh, 0.0f);
    Vec3 br(hw, -hh, 0.0f);
    Vec3 bl(-hw, -hh, 0.0f);
    Vec3 apex(0.0f, 0.0f, length);

    Vec3 nTop = Vec3(0.0f, length, hh).normalized();
    Vec3 nBottom = Vec3(0.0f, -length, hh).normalized();
    Vec3 nRight = Vec3(length, 0.0f, hw).normalized();
    Vec3 nLeft = Vec3(-length, 0.0f, hw).normalized();
    Vec3 nBase(0.0f, 0.0f, -1.0f);

    appendTriangle(out, xform, tr, tl, apex, nTop, col);
    appendTriangle(out, xform, bl, br, apex, nBottom, col);
    appendTriangle(out, xform, br, tr, apex, nRight, col);
    appendTriangle(out, xform, tl, bl, apex, nLeft, col);
    appendQuad(out, xform, tl, bl, br, tr, nBase, col);
}

void appendBox(StaticMeshData& out, const Mat4& xform, float sx, float sy, float sz,
               float r, float g, float b, float tintW) {
    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float col = packRgbaFloat(r, g, b, tintW);
    appendQuad(out, xform, {-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz}, {-hx, hy, hz}, {0, 0, 1}, col);
    appendQuad(out, xform, {hx, -hy, -hz}, {-hx, -hy, -hz}, {-hx, hy, -hz}, {hx, hy, -hz}, {0, 0, -1}, col);
    appendQuad(out, xform, {hx, -hy, hz}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz}, {1, 0, 0}, col);
    appendQuad(out, xform, {-hx, -hy, -hz}, {-hx, -hy, hz}, {-hx, hy, hz}, {-hx, hy, -hz}, {-1, 0, 0}, col);
    appendQuad(out, xform, {-hx, hy, hz}, {hx, hy, hz}, {hx, hy, -hz}, {-hx, hy, -hz}, {0, 1, 0}, col);
    appendQuad(out, xform, {-hx, -hy, -hz}, {hx, -hy, -hz}, {hx, -hy, hz}, {-hx, -hy, hz}, {0, -1, 0}, col);
}

void appendEllipsoid(StaticMeshData& out, const Mat4& xform,
                     float rx, float ry, float rz, int uSteps, int vSteps,
                     float r, float g, float b, float tintW,
                     float normalYBias = 0.0f) {
    float col = packRgbaFloat(r, g, b, tintW);
    uint16_t base = static_cast<uint16_t>(out.vertices.size() / 7);

    for (int iv = 0; iv <= vSteps; ++iv) {
        float phi = kPiMesh * static_cast<float>(iv) / static_cast<float>(vSteps);
        float sp = std::sin(phi);
        float cp = std::cos(phi);
        for (int iu = 0; iu <= uSteps; ++iu) {
            float theta = 2.0f * kPiMesh * static_cast<float>(iu) / static_cast<float>(uSteps);
            float ct = std::cos(theta);
            float st = std::sin(theta);

            Vec3 lp(rx * sp * ct, ry * cp, rz * sp * st);
            Vec3 ln = Vec3(
                sp * ct / std::max(0.01f, rx),
                cp / std::max(0.01f, ry) + normalYBias,
                sp * st / std::max(0.01f, rz)
            ).normalized();
            Vec3 wp = xform.transformPoint(lp);
            Vec3 wn = transformNorm(xform, ln);

            out.vertices.push_back(wp.x);
            out.vertices.push_back(wp.y);
            out.vertices.push_back(wp.z);
            out.vertices.push_back(wn.x);
            out.vertices.push_back(wn.y);
            out.vertices.push_back(wn.z);
            out.vertices.push_back(col);
        }
    }

    int stride = uSteps + 1;
    for (int iv = 0; iv < vSteps; ++iv) {
        for (int iu = 0; iu < uSteps; ++iu) {
            uint16_t a = static_cast<uint16_t>(base + iv * stride + iu);
            uint16_t bIdx = static_cast<uint16_t>(a + 1);
            uint16_t c = static_cast<uint16_t>(a + stride);
            uint16_t d = static_cast<uint16_t>(c + 1);
            out.indices.push_back(a);
            out.indices.push_back(c);
            out.indices.push_back(bIdx);
            out.indices.push_back(bIdx);
            out.indices.push_back(c);
            out.indices.push_back(d);
        }
    }
}

void appendCylinder(StaticMeshData& out, const Mat4& xform,
                    float rx, float heightY, float rz, int segments,
                    float r, float g, float b, float tintW) {
    float col = packRgbaFloat(r, g, b, tintW);
    float hy = heightY * 0.5f;

    // Top & bottom cap centers
    uint16_t topCenter = static_cast<uint16_t>(out.vertices.size() / 7);
    auto pushV = [&](const Vec3& lp, const Vec3& ln) {
        Vec3 wp = xform.transformPoint(lp);
        Vec3 wn = transformNorm(xform, ln);
        out.vertices.push_back(wp.x);
        out.vertices.push_back(wp.y);
        out.vertices.push_back(wp.z);
        out.vertices.push_back(wn.x);
        out.vertices.push_back(wn.y);
        out.vertices.push_back(wn.z);
        out.vertices.push_back(col);
    };
    pushV(Vec3(0.0f, hy, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
    uint16_t botCenter = static_cast<uint16_t>(out.vertices.size() / 7);
    pushV(Vec3(0.0f, -hy, 0.0f), Vec3(0.0f, -1.0f, 0.0f));

    uint16_t ringBase = static_cast<uint16_t>(out.vertices.size() / 7);
    for (int i = 0; i <= segments; ++i) {
        float ang = 2.0f * kPiMesh * static_cast<float>(i) / static_cast<float>(segments);
        float c = std::cos(ang), s = std::sin(ang);
        pushV(Vec3(rx * c, hy, rz * s), Vec3(0.0f, 1.0f, 0.0f));
        pushV(Vec3(rx * c, -hy, rz * s), Vec3(0.0f, -1.0f, 0.0f));
        pushV(Vec3(rx * c, hy, rz * s), Vec3(c, 0.0f, s));
        pushV(Vec3(rx * c, -hy, rz * s), Vec3(c, 0.0f, s));
    }

    for (int i = 0; i < segments; ++i) {
        uint16_t t0 = static_cast<uint16_t>(ringBase + i * 4 + 0);
        uint16_t b0 = static_cast<uint16_t>(ringBase + i * 4 + 1);
        uint16_t st0 = static_cast<uint16_t>(ringBase + i * 4 + 2);
        uint16_t sb0 = static_cast<uint16_t>(ringBase + i * 4 + 3);
        uint16_t t1 = static_cast<uint16_t>(ringBase + (i + 1) * 4 + 0);
        uint16_t b1 = static_cast<uint16_t>(ringBase + (i + 1) * 4 + 1);
        uint16_t st1 = static_cast<uint16_t>(ringBase + (i + 1) * 4 + 2);
        uint16_t sb1 = static_cast<uint16_t>(ringBase + (i + 1) * 4 + 3);

        out.indices.push_back(topCenter);
        out.indices.push_back(t1);
        out.indices.push_back(t0);

        out.indices.push_back(botCenter);
        out.indices.push_back(b0);
        out.indices.push_back(b1);

        out.indices.push_back(st0);
        out.indices.push_back(st1);
        out.indices.push_back(sb0);
        out.indices.push_back(st1);
        out.indices.push_back(sb1);
        out.indices.push_back(sb0);
    }
}

}  // namespace

void AxolotlMeshBuilder::buildUnitBox(StaticMeshData& out, float sx, float sy, float sz,
                                      float r, float g, float b, float tintWeight) {
    out.vertices.clear();
    out.indices.clear();
    appendBox(out, Mat4::identity(), sx, sy, sz, r, g, b, tintWeight);
}

void AxolotlMeshBuilder::buildCylinder(StaticMeshData& out, float diameterX, float heightY, float diameterZ,
                                       int segments, float r, float g, float b, float tintWeight) {
    out.vertices.clear();
    out.indices.clear();
    appendCylinder(out, Mat4::identity(), diameterX * 0.5f, heightY, diameterZ * 0.5f, segments, r, g, b, tintWeight);
}

void AxolotlMeshBuilder::buildTrayPiece(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();
    appendBox(out, Mat4::identity(), 1.0f, 0.4f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
}

void AxolotlMeshBuilder::buildHole(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();
    // Outer swirling rim (raw color alpha=0.0 -> un-tinted indigo rim)
    appendCylinder(out, Mat4::translation(0.0f, -0.14f, 0.0f), 1.6f, 0.28f, 1.6f, 16, 0.26f, 0.30f, 0.56f, 0.0f);
    // Inner dark pit core (alpha=1.0 -> scaled/pulsed via uTint if needed, or dark core)
    appendCylinder(out, Mat4::translation(0.0f, -0.08f, 0.0f), 1.2f, 0.34f, 1.2f, 14, 0.04f, 0.05f, 0.14f, 0.0f);
}

void AxolotlMeshBuilder::buildRockTunnel(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();
    // Pad base (tintWeight=1.0 -> uTint matches occupied axolotl color)
    appendCylinder(out, Mat4::translation(0.0f, -0.14f, 0.0f), 1.325f, 0.20f, 1.275f, 14, 1.0f, 1.0f, 1.0f, 1.0f);
    // Left & right rock pillars + top arch dome (tintWeight=1.0)
    appendBox(out, Mat4::translation(-1.08f, 0.58f, -0.14f) * Mat4::rotationZ(-7.0f * kPiMesh / 180.0f),
              0.46f, 1.25f, 2.15f, 0.92f, 0.90f, 0.92f, 1.0f);
    appendBox(out, Mat4::translation(1.08f, 0.58f, -0.14f) * Mat4::rotationZ(7.0f * kPiMesh / 180.0f),
              0.46f, 1.25f, 2.15f, 0.84f, 0.82f, 0.86f, 1.0f);
    appendEllipsoid(out, Mat4::translation(0.0f, 1.28f, -0.16f), 1.35f, 0.575f, 1.20f, 8, 5, 1.0f, 1.0f, 1.0f, 1.0f);
    // Moss cap (tintWeight=0.5 -> uAccentTint)
    appendEllipsoid(out, Mat4::translation(-0.10f, 1.76f, -0.24f), 0.95f, 0.22f, 0.775f, 8, 5, 1.0f, 1.0f, 1.0f, 0.5f);
    // Dark cave interior (tintWeight=0.0 -> fixed dark)
    appendBox(out, Mat4::translation(0.0f, 0.50f, -0.92f), 1.74f, 1.08f, 0.34f, 0.05f, 0.06f, 0.14f, 0.0f);
}

void AxolotlMeshBuilder::buildAxolotl(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();

    // 1. Front body segment (centered at origin, y + 0.36)
    appendEllipsoid(out, Mat4::translation(0.0f, 0.36f, 0.0f), 0.53f, 0.39f, 0.49f, 9, 6, 1.0f, 1.0f, 1.0f, 1.0f, 0.28f);

    // 2. Rear body segment built directly into the torso (overlapping seamlessly)
    appendEllipsoid(out, Mat4::translation(0.0f, 0.34f, 0.48f), 0.46f, 0.36f, 0.46f, 9, 6, 1.0f, 1.0f, 1.0f, 1.0f, 0.28f);

    // 3. Static elongated pyramid tail built directly into the rear of the body
    // Originates inside rear body at z = +0.42, tapering back 1.25 units to an elongated apex at z = +1.67
    appendPyramid(out, Mat4::translation(0.0f, 0.34f, 0.42f), 0.38f, 0.54f, 1.25f, 1.0f, 1.0f, 1.0f, 1.0f);

    // 4. 4 splayed legs (tintWeight=1.0, slightly darker shade baked into vertex RGB)
    const float legFwd[4] = {0.20f, 0.20f, -0.56f, -0.56f};
    const float legRight[4] = {-0.52f, 0.52f, -0.46f, 0.46f};
    for (int l = 0; l < 4; ++l) {
        float lr = legRight[l];
        float lf = legFwd[l];
        float rot = (lr > 0.0f ? -28.0f : 28.0f) * kPiMesh / 180.0f;
        appendEllipsoid(out, Mat4::translation(lr, 0.16f, -lf) * Mat4::rotationY(rot),
                        0.17f, 0.13f, 0.21f, 6, 4, 1.0f, 1.0f, 1.0f, 1.0f);
    }

    // 5. Wide cute head at forward +0.60 (-Z in local space)
    const float hx = 0.0f, hy = 0.48f, hz = -0.60f;
    appendEllipsoid(out, Mat4::translation(hx, hy, hz), 0.65f, 0.40f, 0.51f, 9, 7, 1.0f, 1.0f, 1.0f, 1.0f);

    // 6. Cute eyes & gentle smile (tintWeight=0.0 -> raw dark vertex colors)
    appendEllipsoid(out, Mat4::translation(hx - 0.35f, hy + 0.28f, hz - 0.34f), 0.11f, 0.11f, 0.11f, 6, 4, 0.08f, 0.09f, 0.14f, 0.0f);
    appendEllipsoid(out, Mat4::translation(hx + 0.35f, hy + 0.28f, hz - 0.34f), 0.11f, 0.11f, 0.11f, 6, 4, 0.08f, 0.09f, 0.14f, 0.0f);
    appendBox(out, Mat4::translation(hx, hy + 0.06f, hz - 0.52f), 0.36f, 0.09f, 0.14f, 0.20f, 0.10f, 0.22f, 0.0f);

    // 7. 6 external feathery gills (tintWeight=0.5 -> uAccentTint)
    const float gillAngles[3] = {-26.0f, 0.0f, 26.0f};
    const float gillYs[3] = {0.24f, 0.10f, -0.04f};
    for (int gIdx = 0; gIdx < 3; ++gIdx) {
        float baseAngle = gillAngles[gIdx];
        float gy = hy + gillYs[gIdx];
        float gBack = -(-0.06f - gIdx * 0.06f);
        float gOut = 0.64f;

        Mat4 leftXform = Mat4::translation(-gOut, gy, hz + gBack) *
                         Mat4::rotationY(baseAngle * kPiMesh / 180.0f) *
                         Mat4::rotationZ((baseAngle * 0.6f) * kPiMesh / 180.0f);
        appendBox(out, leftXform, 0.56f, 0.14f, 0.14f, 1.0f, 1.0f, 1.0f, 0.5f);

        Mat4 rightXform = Mat4::translation(gOut, gy, hz + gBack) *
                          Mat4::rotationY(-baseAngle * kPiMesh / 180.0f) *
                          Mat4::rotationZ((-baseAngle * 0.6f) * kPiMesh / 180.0f);
        appendBox(out, rightXform, 0.56f, 0.14f, 0.14f, 1.0f, 1.0f, 1.0f, 0.5f);
    }
}

void AxolotlMeshBuilder::buildAxolotlFront(StaticMeshData& out) {
    buildAxolotl(out);
}

void AxolotlMeshBuilder::buildAxolotlRear(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();
    // Standalone static elongated pyramid tail (retained for backward compatibility / tests)
    appendPyramid(out, Mat4::translation(0.0f, 0.34f, 0.0f), 0.38f, 0.54f, 1.25f, 0.90f, 0.90f, 0.90f, 1.0f);
}

}  // namespace axolotl
