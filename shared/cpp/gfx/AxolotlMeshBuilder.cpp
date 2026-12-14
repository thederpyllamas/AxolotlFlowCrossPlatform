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

void AxolotlMeshBuilder::buildMergedTray(StaticMeshData& out, float boardW, float boardD) {
    out.vertices.clear();
    out.indices.clear();
    appendBox(out, Mat4::translation(0.0f, -0.36f, 0.0f),
              boardW + 3.4f, 0.4f * 1.8f, boardD + 3.4f, 0.29f, 0.31f, 0.58f, 0.0f);
    appendBox(out, Mat4::translation(0.0f, -0.26f, 0.0f),
              boardW + 0.5f, 0.4f * 1.0f, boardD + 0.5f, 0.09f, 0.10f, 0.26f, 0.0f);
    appendBox(out, Mat4::translation(0.0f, -0.18f, 0.0f),
              boardW + 0.15f, 0.4f * 0.625f, boardD + 0.15f, 0.10f, 0.12f, 0.29f, 0.0f);
}

void AxolotlMeshBuilder::buildHole(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();
    // Outer swirling rim (raw color alpha=0.0 -> un-tinted indigo rim)
    appendCylinder(out, Mat4::translation(0.0f, -0.14f, 0.0f), 1.6f, 0.28f, 1.6f, 16, 0.26f, 0.30f, 0.56f, 0.0f);
    // Inner dark pit core (alpha=1.0 -> scaled/pulsed via uTint if needed, or dark core)
    appendCylinder(out, Mat4::translation(0.0f, -0.08f, 0.0f), 1.2f, 0.34f, 1.2f, 14, 0.04f, 0.05f, 0.14f, 0.0f);
}

void AxolotlMeshBuilder::buildLilyPad(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();

    const int segments = 16;
    const int skipStart = 1;  // Leave a 2-wedge (45 deg) V-notch at front-right
    const int skipCount = 2;
    const float notchYaw = 0.35f;

    auto pushNotchedDisc = [&](float rx, float rz, float yBot, float yTop,
                               float r, float g, float b, float tintW) {
        float col = packRgbaFloat(r, g, b, tintW);
        uint16_t topCenter = static_cast<uint16_t>(out.vertices.size() / 7);
        auto pushV = [&](const Vec3& p, const Vec3& n) {
            out.vertices.push_back(p.x);
            out.vertices.push_back(p.y);
            out.vertices.push_back(p.z);
            out.vertices.push_back(n.x);
            out.vertices.push_back(n.y);
            out.vertices.push_back(n.z);
            out.vertices.push_back(col);
        };
        pushV(Vec3(0.0f, yTop, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
        uint16_t botCenter = static_cast<uint16_t>(out.vertices.size() / 7);
        pushV(Vec3(0.0f, yBot, 0.0f), Vec3(0.0f, -1.0f, 0.0f));

        int arcSteps = segments - skipCount;
        uint16_t ringBase = static_cast<uint16_t>(out.vertices.size() / 7);
        for (int i = 0; i <= arcSteps; ++i) {
            int segIdx = skipStart + skipCount + i;
            float ang = notchYaw + 2.0f * kPiMesh * static_cast<float>(segIdx) / static_cast<float>(segments);
            float c = std::cos(ang), s = std::sin(ang);
            pushV(Vec3(rx * c, yTop, rz * s), Vec3(0.0f, 1.0f, 0.0f));
            pushV(Vec3(rx * c, yBot, rz * s), Vec3(0.0f, -1.0f, 0.0f));
            pushV(Vec3(rx * c, yTop, rz * s), Vec3(c, 0.0f, s));
            pushV(Vec3(rx * c, yBot, rz * s), Vec3(c, 0.0f, s));
        }

        for (int i = 0; i < arcSteps; ++i) {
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

        // Close the two V-notch side faces cleanly
        float angStart = notchYaw + 2.0f * kPiMesh * static_cast<float>(skipStart + skipCount) / static_cast<float>(segments);
        float angEnd = notchYaw + 2.0f * kPiMesh * static_cast<float>(skipStart) / static_cast<float>(segments);
        Vec3 pStart(rx * std::cos(angStart), 0.0f, rz * std::sin(angStart));
        Vec3 pEnd(rx * std::cos(angEnd), 0.0f, rz * std::sin(angEnd));
        Vec3 nStart(std::sin(angStart), 0.0f, -std::cos(angStart));
        Vec3 nEnd(-std::sin(angEnd), 0.0f, std::cos(angEnd));

        appendQuad(out, Mat4::identity(),
                   Vec3(0.0f, yBot, 0.0f), Vec3(pStart.x, yBot, pStart.z),
                   Vec3(pStart.x, yTop, pStart.z), Vec3(0.0f, yTop, 0.0f),
                   nStart.normalized(), col);
        appendQuad(out, Mat4::identity(),
                   Vec3(pEnd.x, yBot, pEnd.z), Vec3(0.0f, yBot, 0.0f),
                   Vec3(0.0f, yTop, 0.0f), Vec3(pEnd.x, yTop, pEnd.z),
                   nEnd.normalized(), col);
    };

    // 1. Dark water-shadow rim underneath the pad (raw vertex color)
    pushNotchedDisc(1.22f, 1.14f, -0.03f, 0.01f, 0.12f, 0.34f, 0.26f, 0.0f);

    // 2. Main lush green lily pad surface at ground level (tintWeight=1.0 -> uTint)
    pushNotchedDisc(1.12f, 1.04f, 0.01f, 0.07f, 0.94f, 0.98f, 0.94f, 1.0f);

    // 3. Subtle radial leaf veins & small lotus accent bud on back-left edge (tintWeight=0.5 -> uAccentTint)
    const float veinAngles[3] = {2.1f, 3.6f, 5.0f};
    for (int v = 0; v < 3; ++v) {
        Mat4 vx = Mat4::rotationY(veinAngles[v]) * Mat4::translation(0.42f, 0.075f, 0.0f);
        appendBox(out, vx, 0.72f, 0.018f, 0.055f, 0.92f, 0.98f, 0.92f, 0.5f);
    }
    appendCylinder(out, Mat4::translation(-0.62f, 0.085f, -0.44f),
                   0.16f, 0.09f, 0.16f, 8, 1.0f, 1.0f, 1.0f, 0.5f);
}

void AxolotlMeshBuilder::buildAxolotl(StaticMeshData& out) {
    out.vertices.clear();
    out.indices.clear();

    // 1. Front body segment (low-poly box)
    appendBox(out, Mat4::translation(0.0f, 0.36f, 0.0f), 0.98f, 0.72f, 0.92f, 1.0f, 1.0f, 1.0f, 1.0f);

    // 2. Rear body segment (low-poly box)
    appendBox(out, Mat4::translation(0.0f, 0.34f, 0.46f), 0.86f, 0.66f, 0.86f, 1.0f, 1.0f, 1.0f, 1.0f);

    // 3. Static elongated pyramid tail
    appendPyramid(out, Mat4::translation(0.0f, 0.34f, 0.42f), 0.38f, 0.54f, 1.25f, 1.0f, 1.0f, 1.0f, 1.0f);

    // 4. 4 splayed legs (low-poly boxes)
    const float legFwd[4] = {0.20f, 0.20f, -0.56f, -0.56f};
    const float legRight[4] = {-0.52f, 0.52f, -0.46f, 0.46f};
    for (int l = 0; l < 4; ++l) {
        float lr = legRight[l];
        float lf = legFwd[l];
        float rot = (lr > 0.0f ? -28.0f : 28.0f) * kPiMesh / 180.0f;
        appendBox(out, Mat4::translation(lr, 0.16f, -lf) * Mat4::rotationY(rot),
                  0.32f, 0.22f, 0.38f, 1.0f, 1.0f, 1.0f, 1.0f);
    }

    // 5. Wide cute head at forward +0.60 (-Z in local space) (low-poly box)
    const float hx = 0.0f, hy = 0.48f, hz = -0.60f;
    appendBox(out, Mat4::translation(hx, hy, hz), 1.22f, 0.74f, 0.96f, 1.0f, 1.0f, 1.0f, 1.0f);

    // 6. Cute eyes & gentle smile (tintWeight=0.0 -> raw dark vertex colors)
    appendBox(out, Mat4::translation(hx - 0.35f, hy + 0.34f, hz - 0.36f), 0.20f, 0.20f, 0.20f, 0.08f, 0.09f, 0.14f, 0.0f);
    appendBox(out, Mat4::translation(hx + 0.35f, hy + 0.34f, hz - 0.36f), 0.20f, 0.20f, 0.20f, 0.08f, 0.09f, 0.14f, 0.0f);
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

}  // namespace axolotl
