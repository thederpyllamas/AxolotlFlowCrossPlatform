#include "AxolotlMeshBuilder.hpp"
#include "AxolotlMeshData.hpp"

#include <cmath>
#include <cstring>
#include <utility>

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

void appendEyeTriangle(StaticMeshData& out, const Vec3& p0, Vec3 p1, Vec3 p2,
                       const Vec3& center, float packedCol) {
    Vec3 normal = Vec3::cross(p1 - p0, p2 - p0);
    const Vec3 faceCenter = (p0 + p1 + p2) * (1.0f / 3.0f);
    if (Vec3::dot(normal, faceCenter - center) < 0.0f) {
        std::swap(p1, p2);
        normal = normal * -1.0f;
    }
    appendTriangle(out, Mat4::identity(), p0, p1, p2, normal.normalized(), packedCol);
}

void appendEye(StaticMeshData& out, const Vec3& surfacePoint, const Vec3& surfaceNormal,
               float packedCol) {
    constexpr int segments = 8;
    const Vec3 normal = surfaceNormal.normalized();
    const Vec3 horizontal = Vec3::cross(Vec3(0.0f, 1.0f, 0.0f), normal).normalized();
    const Vec3 vertical = Vec3::cross(normal, horizontal).normalized();
    const Vec3 center = surfacePoint + normal * 0.025f;
    const float radiusX = 0.058f;
    const float radiusY = 0.05f;
    const float radiusDepth = 0.03f;
    Vec3 rings[3][segments];
    for (int ring = 0; ring < 3; ++ring) {
        const float latitude = (static_cast<float>(ring) - 1.0f) * kPiMesh * 0.25f;
        const float ringRadius = std::cos(latitude);
        for (int segment = 0; segment < segments; ++segment) {
            const float longitude = 2.0f * kPiMesh * static_cast<float>(segment) /
                                    static_cast<float>(segments);
            rings[ring][segment] =
                center +
                horizontal * (radiusX * ringRadius * std::cos(longitude)) +
                vertical * (radiusY * ringRadius * std::sin(longitude)) +
                normal * (radiusDepth * std::sin(latitude));
        }
    }

    const Vec3 south = center - normal * radiusDepth;
    const Vec3 north = center + normal * radiusDepth;
    for (int segment = 0; segment < segments; ++segment) {
        const int next = (segment + 1) % segments;
        appendEyeTriangle(out, south, rings[0][segment], rings[0][next], center, packedCol);
        appendEyeTriangle(out, north, rings[2][next], rings[2][segment], center, packedCol);
        for (int ring = 0; ring < 2; ++ring) {
            appendEyeTriangle(out, rings[ring][segment], rings[ring][next],
                              rings[ring + 1][next], center, packedCol);
            appendEyeTriangle(out, rings[ring][segment], rings[ring + 1][next],
                              rings[ring + 1][segment], center, packedCol);
        }
    }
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

    const Vec3 lightDir = Vec3(0.3f, 0.8f, -0.5f).normalized();
    const Mat4 identity = Mat4::identity();
    const size_t triangleCount = sizeof(kAxolotlMeshIndices) / sizeof(kAxolotlMeshIndices[0]);
    for (size_t i = 0; i < triangleCount; ++i) {
        const uint16_t* face = kAxolotlMeshIndices[i];
        const uint16_t i0 = face[0], i1 = face[1], i2 = face[2];
        const Vec3 p0(kAxolotlMeshVertices[i0][0], kAxolotlMeshVertices[i0][1], kAxolotlMeshVertices[i0][2]);
        const Vec3 p1(kAxolotlMeshVertices[i1][0], kAxolotlMeshVertices[i1][1], kAxolotlMeshVertices[i1][2]);
        const Vec3 p2(kAxolotlMeshVertices[i2][0], kAxolotlMeshVertices[i2][1], kAxolotlMeshVertices[i2][2]);
        const Vec3 normal = Vec3::cross(p1 - p0, p2 - p0).normalized();
        const Vec3 center = (p0 + p1 + p2) * (1.0f / 3.0f);
        const bool isGill = std::fabs(center.x) > 0.42f &&
                            center.y > 0.30f && center.y < 0.88f &&
                            center.z > 0.75f;
        const float shade = isGill ? 1.0f : 0.28f + 0.72f * std::fabs(Vec3::dot(normal, lightDir));
        const float color = packRgbaFloat(shade, shade, shade, isGill ? 0.5f : 1.0f);
        appendTriangle(out, identity, p0, p1, p2, normal, color);
    }

    const float eyeColor = packRgbaFloat(0.02f, 0.025f, 0.04f, 0.0f);
    // Surface anchors on the two front-facing cheeks of the reduced mesh.
    appendEye(out, {-0.30f, 0.61f, 1.43806f}, {-0.46133f, 0.41993f, 0.78156f}, eyeColor);
    appendEye(out, {0.30f, 0.61f, 1.43669f}, {0.45077f, 0.73627f, 0.50469f}, eyeColor);

    // Center the model's surface-area pivot on the simulation's world position.
    constexpr float kAxolotlPivotOffsetZ = 0.60f;
    for (size_t i = 2; i < out.vertices.size(); i += 7) {
        out.vertices[i] -= kAxolotlPivotOffsetZ;
    }
}

}  // namespace axolotl
