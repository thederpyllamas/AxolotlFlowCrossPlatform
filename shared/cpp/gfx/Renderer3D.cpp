#include "Renderer3D.hpp"
#include "GlShaders.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr float kPi3D = 3.1415926535f;
constexpr float kRadToDeg = 180.0f / kPi3D;

GLuint compileShader3D(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(s);
        return 0;
    }
    return s;
}

inline float packFxColor(float r, float g, float b) {
    uint32_t ri = static_cast<uint32_t>(clampf(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = static_cast<uint32_t>(clampf(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = static_cast<uint32_t>(clampf(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t abgr = 0xFF000000u | (bi << 16) | (gi << 8) | ri;
    float out = 0.0f;
    std::memcpy(&out, &abgr, sizeof(float));
    return out;
}

}  // namespace

bool Renderer3D::createStaticMesh(GpuMesh& out, const StaticMeshData& data) {
    if (data.vertices.empty() || data.indices.empty()) return false;
    glGenBuffers(1, &out.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, out.vbo);
    glBufferData(GL_ARRAY_BUFFER, data.vertices.size() * sizeof(float), data.vertices.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &out.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, data.indices.size() * sizeof(uint16_t), data.indices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    out.indexCount = static_cast<GLsizei>(data.indices.size());
    return true;
}

void Renderer3D::destroyMesh(GpuMesh& m) {
    if (m.vbo) { glDeleteBuffers(1, &m.vbo); m.vbo = 0; }
    if (m.ibo) { glDeleteBuffers(1, &m.ibo); m.ibo = 0; }
    m.indexCount = 0;
}

bool Renderer3D::init(GpuQuality initialQuality) {
    gpuQuality_ = initialQuality;

    GLuint vs = compileShader3D(GL_VERTEX_SHADER, getVert3DShader());
    GLuint fs = compileShader3D(GL_FRAGMENT_SHADER, getFrag3DShader());
    if (!vs || !fs) return false;

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }

    attrPos_ = glGetAttribLocation(program_, "aPos");
    attrNormal_ = glGetAttribLocation(program_, "aNormal");
    attrColor_ = glGetAttribLocation(program_, "aColor");
    locMvp_ = glGetUniformLocation(program_, "uMvp");
    locModel_ = glGetUniformLocation(program_, "uModel");
    locTint_ = glGetUniformLocation(program_, "uTint");
    locAccentTint_ = glGetUniformLocation(program_, "uAccentTint");
    locAmbient_ = glGetUniformLocation(program_, "uAmbient");
    locLightDir0_ = glGetUniformLocation(program_, "uLightDir0");
    locLightCol0_ = glGetUniformLocation(program_, "uLightCol0");
    locLightDir1_ = glGetUniformLocation(program_, "uLightDir1");
    locLightCol1_ = glGetUniformLocation(program_, "uLightCol1");
    locUseLighting_ = glGetUniformLocation(program_, "uUseLighting");

    StaticMeshData tmp;
    AxolotlMeshBuilder::buildTrayPiece(tmp);
    createStaticMesh(trayMesh_, tmp);

    AxolotlMeshBuilder::buildHole(tmp);
    createStaticMesh(holeMesh_, tmp);

    AxolotlMeshBuilder::buildRockTunnel(tmp);
    createStaticMesh(rockTunnelMesh_, tmp);

    AxolotlMeshBuilder::buildAxolotlFront(tmp);
    createStaticMesh(axolotlFrontMesh_, tmp);

    AxolotlMeshBuilder::buildAxolotlRear(tmp);
    createStaticMesh(axolotlRearMesh_, tmp);

    AxolotlMeshBuilder::buildUnitBox(tmp, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(unitBoxMesh_, tmp);

    AxolotlMeshBuilder::buildUnitBox(tmp, 0.28f, 0.18f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(tongueMesh_, tmp);

    AxolotlMeshBuilder::buildCylinder(tmp, 3.0f, 0.14f, 3.0f, 16, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(selectRingMesh_, tmp);

    AxolotlMeshBuilder::buildCylinder(tmp, 1.0f, 0.04f, 1.0f, 14, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(rippleRingMesh_, tmp);

    AxolotlMeshBuilder::buildCylinder(tmp, 1.55f, 0.02f, 1.95f, 12, 0.05f, 0.06f, 0.18f, 0.0f);
    createStaticMesh(shadowDiscMesh_, tmp);

    // Dynamic voxel mesh VBO/IBO
    glGenBuffers(1, &voxelMesh_.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, voxelMesh_.vbo);
    glBufferData(GL_ARRAY_BUFFER, kMaxMeshVerts * kFloatsPerVert * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glGenBuffers(1, &voxelMesh_.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, voxelMesh_.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, kMaxMeshIndices * sizeof(uint16_t), nullptr, GL_DYNAMIC_DRAW);
    voxelMesh_.indexCount = 0;

    // Dynamic FX mesh VBO + static IBO
    fxVerts_.resize(kMaxFxBoxes * kFloatsPerBox, 0.0f);
    glGenBuffers(1, &fxMesh_.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, fxMesh_.vbo);
    glBufferData(GL_ARRAY_BUFFER, fxVerts_.size() * sizeof(float), nullptr, GL_DYNAMIC_DRAW);

    std::vector<uint16_t> staticFxIdx(kMaxFxBoxes * kIndicesPerBox);
    size_t cursor = 0;
    for (int b = 0; b < kMaxFxBoxes; ++b) {
        uint16_t baseV = static_cast<uint16_t>(b * kVertsPerBox);
        for (int f = 0; f < 6; ++f) {
            uint16_t v = static_cast<uint16_t>(baseV + f * 4);
            staticFxIdx[cursor++] = v;
            staticFxIdx[cursor++] = static_cast<uint16_t>(v + 1);
            staticFxIdx[cursor++] = static_cast<uint16_t>(v + 2);
            staticFxIdx[cursor++] = v;
            staticFxIdx[cursor++] = static_cast<uint16_t>(v + 2);
            staticFxIdx[cursor++] = static_cast<uint16_t>(v + 3);
        }
    }
    glGenBuffers(1, &fxMesh_.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, fxMesh_.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, staticFxIdx.size() * sizeof(uint16_t), staticFxIdx.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

void Renderer3D::shutdown() {
    destroyMesh(trayMesh_);
    destroyMesh(holeMesh_);
    destroyMesh(rockTunnelMesh_);
    destroyMesh(axolotlFrontMesh_);
    destroyMesh(axolotlRearMesh_);
    destroyMesh(unitBoxMesh_);
    destroyMesh(tongueMesh_);
    destroyMesh(selectRingMesh_);
    destroyMesh(rippleRingMesh_);
    destroyMesh(shadowDiscMesh_);
    destroyMesh(voxelMesh_);
    destroyMesh(fxMesh_);
    if (program_) {
        glDeleteProgram(program_);
        program_ = 0;
    }
}

void Renderer3D::setGpuQuality(GpuQuality quality) {
    gpuQuality_ = quality;
}

void Renderer3D::updateCameraFraming(int boardW, int boardD, int screenW, int screenH) {
    float aspect = (screenW > 0) ? (static_cast<float>(screenH) / static_cast<float>(screenW)) : 1.77f;
    float focusZ = 11.0f;
    float neededW = std::max(static_cast<float>(boardW) + 6.2f, 30.0f);
    float neededH = (static_cast<float>(boardD) + 33.5f) / 0.83f;
    float worldWidth = std::max(neededW, neededH / std::max(0.45f, aspect));

    camera_.viewportWidth = worldWidth;
    camera_.viewportHeight = worldWidth * aspect;
    camera_.nearPlane = 1.0f;
    camera_.farPlane = 300.0f;
    camera_.position = Vec3(0.0f, 84.0f, 22.0f + focusZ);
    camera_.target = Vec3(0.0f, 0.0f, focusZ);
    camera_.up = Vec3(0.0f, 0.0f, -1.0f);
    camera_.update();
}

void Renderer3D::renderBackdropOnly(int screenW, int screenH) {
    drawCalls_ = 0;
    glViewport(0, 0, std::max(1, screenW), std::max(1, screenH));
    glClearColor(0.14f, 0.16f, 0.38f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

float Renderer3D::queuePodAnimatedZ(float frontZ, int rowFromFront, float stepTimer, int startRow) const {
    if (stepTimer <= 0.0f || rowFromFront < startRow) {
        return frontZ + static_cast<float>(rowFromFront) * 5.6f;
    }
    float frac = clampf(stepTimer / 0.22f, 0.0f, 1.0f);
    float smooth = frac * frac * (3.0f - 2.0f * frac);
    return frontZ + (static_cast<float>(rowFromFront) + smooth) * 5.6f;
}

Vec3 Renderer3D::projectWorldToScreen(const Vec3& world, float screenW, float screenH) const {
    return camera_.project(world, screenW, screenH);
}

void Renderer3D::syncVoxelMeshIfDirty(GameSimulation& sim) {
    if (!sim.rebuildVoxelMeshIfDirty(voxelVerts_, voxelIndices_)) return;
    if (voxelIndices_.empty() || voxelVerts_.empty()) {
        voxelMesh_.indexCount = 0;
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, voxelMesh_.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, voxelVerts_.size() * sizeof(float), voxelVerts_.data());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, voxelMesh_.ibo);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, voxelIndices_.size() * sizeof(int16_t), voxelIndices_.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    voxelMesh_.indexCount = static_cast<GLsizei>(voxelIndices_.size());
}

void Renderer3D::bindShaderCommon(bool isVoxelLight) {
    if (isVoxelLight) {
        Vec3 d0 = Vec3(-0.25f, -1.0f, -0.35f).normalized();
        glUniform3f(locAmbient_, 0.84f, 0.84f, 0.86f);
        glUniform3f(locLightDir0_, d0.x, d0.y, d0.z);
        glUniform3f(locLightCol0_, 0.24f, 0.24f, 0.22f);
        glUniform3f(locLightDir1_, 0.0f, -1.0f, 0.0f);
        glUniform3f(locLightCol1_, 0.0f, 0.0f, 0.0f);
    } else if (gpuQuality_ == GpuQuality::FAST) {
        Vec3 d0 = Vec3(-0.28f, -1.0f, -0.45f).normalized();
        Vec3 d1 = Vec3(0.35f, -0.8f, -0.45f).normalized();
        glUniform3f(locAmbient_, 0.78f, 0.78f, 0.81f);
        glUniform3f(locLightDir0_, d0.x, d0.y, d0.z);
        glUniform3f(locLightCol0_, 0.42f, 0.42f, 0.40f);
        glUniform3f(locLightDir1_, d1.x, d1.y, d1.z);
        glUniform3f(locLightCol1_, 0.26f, 0.25f, 0.26f);
    } else {
        Vec3 d0 = Vec3(-0.28f, -1.0f, -0.45f).normalized();
        Vec3 d1 = Vec3(0.35f, -0.8f, -0.45f).normalized();
        glUniform3f(locAmbient_, 0.74f, 0.74f, 0.77f);
        glUniform3f(locLightDir0_, d0.x, d0.y, d0.z);
        glUniform3f(locLightCol0_, 0.45f, 0.45f, 0.43f);
        glUniform3f(locLightDir1_, d1.x, d1.y, d1.z);
        glUniform3f(locLightCol1_, 0.32f, 0.31f, 0.30f);
    }
}

void Renderer3D::drawMesh(const GpuMesh& mesh, const Mat4& model,
                          float r, float g, float b, float a,
                          float ar, float ag, float ab, float aa,
                          bool useLighting) {
    if (!mesh.vbo || !mesh.ibo || mesh.indexCount <= 0) return;
    Mat4 mvp = camera_.combined * model;
    glUniformMatrix4fv(locMvp_, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(locModel_, 1, GL_FALSE, model.m);
    glUniform4f(locTint_, r, g, b, a);
    glUniform4f(locAccentTint_, ar, ag, ab, aa);
    glUniform1f(locUseLighting_, useLighting ? 1.0f : 0.0f);

    glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);

    const GLsizei stride = kFloatsPerVert * sizeof(float);
    glVertexAttribPointer(attrPos_, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(0));
    glVertexAttribPointer(attrNormal_, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(12));
    glVertexAttribPointer(attrColor_, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<const void*>(24));

    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_SHORT, nullptr);
    ++drawCalls_;
}

void Renderer3D::getColorOrMystery(const std::array<PaletteColor, kPaletteSize>& palette,
                                   int colorId, float mult, float& outR, float& outG, float& outB) const {
    if (colorId < 0) {
        outR = clampf(0.56f * mult, 0.0f, 1.0f);
        outG = clampf(0.54f * mult, 0.0f, 1.0f);
        outB = clampf(0.74f * mult, 0.0f, 1.0f);
        return;
    }
    int idx = clampVal(colorId, 0, kPaletteSize - 1);
    const PaletteColor& pc = palette[idx];
    outR = clampf(pc.r * mult, 0.0f, 1.0f);
    outG = clampf(pc.g * mult, 0.0f, 1.0f);
    outB = clampf(pc.b * mult, 0.0f, 1.0f);
}

void Renderer3D::getGillAccent(const std::array<PaletteColor, kPaletteSize>& palette,
                               int colorId, float mult, float& outR, float& outG, float& outB) const {
    if (colorId < 0) {
        outR = clampf(0.72f * mult, 0.0f, 1.0f);
        outG = clampf(0.56f * mult, 0.0f, 1.0f);
        outB = clampf(0.86f * mult, 0.0f, 1.0f);
        return;
    }
    int idx = clampVal(colorId, 0, kPaletteSize - 1);
    const PaletteColor& pc = palette[idx];
    float gr = (pc.r > 0.75f && pc.g < 0.6f) ? 0.42f : 1.0f;
    float gg = (pc.r > 0.75f && pc.g < 0.6f) ? 0.88f : 0.36f;
    float gb = (pc.b > 0.7f) ? 0.68f : 0.74f;
    outR = clampf(gr * mult, 0.0f, 1.0f);
    outG = clampf(gg * mult, 0.0f, 1.0f);
    outB = clampf(gb * mult, 0.0f, 1.0f);
}

void Renderer3D::drawAxolotl(
    const std::array<PaletteColor, kPaletteSize>& palette,
    float x, float y, float z,
    float yawRad, int colorId, float scale,
    float tailPhase, float chewPulse,
    bool showSelectRing, int freezeCount, int chainId,
    bool dimmed, float multOverride, bool drawShadowDisc
) {
    float mult = dimmed ? 0.78f : multOverride;
    float bodyR = 1.0f, bodyG = 1.0f, bodyB = 1.0f;
    float gillR = 1.0f, gillG = 0.4f, gillB = 0.7f;
    getColorOrMystery(palette, colorId, mult, bodyR, bodyG, bodyB);
    getGillAccent(palette, colorId, mult, gillR, gillG, gillB);

    float rotRad = yawRad - kPi3D * 0.5f;
    float squash = 1.0f + chewPulse * 0.18f;
    float fwdX = std::cos(-yawRad);
    float fwdZ = std::sin(-yawRad);
    float rightX = -fwdZ;
    float rightZ = fwdX;
    float slither1 = std::sin(tailPhase) * 0.14f * scale;
    float slither2 = std::sin(tailPhase - 1.1f) * 0.22f * scale;

    if (drawShadowDisc) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        Mat4 sm = Mat4::translation(x + 0.18f * scale, -0.05f, z + 0.22f * scale) *
                  Mat4::rotationY(rotRad) *
                  Mat4::scaling(scale, 1.0f, scale);
        float alpha = (gpuQuality_ == GpuQuality::HIGH) ? 0.34f : 0.24f;
        drawMesh(shadowDiscMesh_, sm, 1.0f, 1.0f, 1.0f, alpha, 1.0f, 1.0f, 1.0f, 1.0f, false);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // Front assembly (body1 + 4 legs + head + eyes/smile + 6 gills) = 1 draw call
    float b1x = x + rightX * slither1 * 0.5f;
    float b1z = z + rightZ * slither1 * 0.5f;
    Mat4 mFront = Mat4::translation(b1x, y, b1z) *
                  Mat4::rotationY(rotRad) *
                  Mat4::scaling(scale * squash, scale, scale);
    drawMesh(axolotlFrontMesh_, mFront, bodyR, bodyG, bodyB, 1.0f, gillR, gillG, gillB, 1.0f, true);

    // Rear assembly (body2 + paddle tail fin) = 1 draw call
    float b2x = x - fwdX * 0.62f * scale + rightX * slither2 * 0.6f;
    float b2z = z - fwdZ * 0.62f * scale + rightZ * slither2 * 0.6f;
    float tailSwingRad = std::sin(tailPhase) * 16.0f * (kPi3D / 180.0f);
    Mat4 mRear = Mat4::translation(b2x, y, b2z) *
                 Mat4::rotationY(rotRad + tailSwingRad) *
                 Mat4::scaling(scale, scale, scale);
    drawMesh(axolotlRearMesh_, mRear, bodyR, bodyG, bodyB, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);

    if (showSelectRing) {
        Mat4 mRing = Mat4::translation(x, y - 0.14f, z) *
                     Mat4::scaling(scale * 0.68f, 1.0f, scale * 0.68f);
        drawMesh(selectRingMesh_, mRing, 1.0f, 0.96f, 0.52f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    }
    if (freezeCount > 0) {
        float iceSize = scale * 1.45f;
        Mat4 mIce = Mat4::translation(x, y + 0.30f * scale, z) *
                    Mat4::scaling(iceSize, iceSize * 0.65f, iceSize);
        drawMesh(unitBoxMesh_, mIce, 0.55f, 0.90f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    }
    if (chainId > 0) {
        Mat4 mChain = Mat4::translation(x, y - 0.10f, z) *
                      Mat4::scaling(scale * 1.48f, 0.16f, scale * 1.48f);
        drawMesh(unitBoxMesh_, mChain, 1.0f, 0.82f, 0.22f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, true);
    }
}

void Renderer3D::emitFxBox(float cx, float cy, float cz,
                           float sx, float sy, float sz,
                           float yawDeg, float r, float g, float b) {
    int maxAllowed = (gpuQuality_ == GpuQuality::FAST) ? 48 : ((gpuQuality_ == GpuQuality::BALANCED) ? 84 : kMaxFxBoxes);
    if (fxBoxCount_ >= maxAllowed || sx <= 1e-4f || sy <= 1e-4f || sz <= 1e-4f) return;

    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float yawRad = yawDeg * (kPi3D / 180.0f);
    float cosA = (yawDeg == 0.0f) ? 1.0f : std::cos(yawRad);
    float sinA = (yawDeg == 0.0f) ? 0.0f : std::sin(yawRad);
    float col = packFxColor(r, g, b);

    int base = fxBoxCount_ * kFloatsPerBox;
    ++fxBoxCount_;

    auto putVert = [&](float lx, float ly, float lz, float nx, float ny, float nz) {
        fxVerts_[base++] = cx + lx * cosA + lz * sinA;
        fxVerts_[base++] = cy + ly;
        fxVerts_[base++] = cz - lx * sinA + lz * cosA;
        fxVerts_[base++] = nx;
        fxVerts_[base++] = ny;
        fxVerts_[base++] = nz;
        fxVerts_[base++] = col;
    };

    putVert(-hx, -hy, hz, sinA, 0, cosA);
    putVert(hx, -hy, hz, sinA, 0, cosA);
    putVert(hx, hy, hz, sinA, 0, cosA);
    putVert(-hx, hy, hz, sinA, 0, cosA);

    putVert(hx, -hy, -hz, -sinA, 0, -cosA);
    putVert(-hx, -hy, -hz, -sinA, 0, -cosA);
    putVert(-hx, hy, -hz, -sinA, 0, -cosA);
    putVert(hx, hy, -hz, -sinA, 0, -cosA);

    putVert(hx, -hy, hz, cosA, 0, -sinA);
    putVert(hx, -hy, -hz, cosA, 0, -sinA);
    putVert(hx, hy, -hz, cosA, 0, -sinA);
    putVert(hx, hy, hz, cosA, 0, -sinA);

    putVert(-hx, -hy, -hz, -cosA, 0, sinA);
    putVert(-hx, -hy, hz, -cosA, 0, sinA);
    putVert(-hx, hy, hz, -cosA, 0, sinA);
    putVert(-hx, hy, -hz, -cosA, 0, sinA);

    putVert(-hx, hy, hz, 0, 1, 0);
    putVert(hx, hy, hz, 0, 1, 0);
    putVert(hx, hy, -hz, 0, 1, 0);
    putVert(-hx, hy, -hz, 0, 1, 0);

    putVert(-hx, -hy, -hz, 0, -1, 0);
    putVert(hx, -hy, -hz, 0, -1, 0);
    putVert(hx, -hy, hz, 0, -1, 0);
    putVert(-hx, -hy, hz, 0, -1, 0);
}

void Renderer3D::render(
    float dt,
    const GameSimulation& sim,
    int screenW,
    int screenH,
    int selectedQueueCol,
    float selectionFlashTimer,
    bool handModeActive,
    bool superShooterActive
) {
    elapsed_ += dt;
    drawCalls_ = 0;
    fxBoxCount_ = 0;

    glViewport(0, 0, std::max(1, screenW), std::max(1, screenH));
    glClearColor(0.17f, 0.18f, 0.42f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);

    if (!program_) return;
    glUseProgram(program_);
    glEnableVertexAttribArray(attrPos_);
    glEnableVertexAttribArray(attrNormal_);
    glEnableVertexAttribArray(attrColor_);

    bindShaderCommon(false);

    float bw = static_cast<float>(sim.boardWidth());
    float bd = static_cast<float>(sim.boardDepth());
    float halfTrackD = bd * 0.5f + 2.0f;
    float spacing = sim.laneSpacing();
    float unitScale = clampf(spacing / 2.85f, 1.35f, 2.15f);
    const auto& palette = sim.palette();

    // 1. Framed recessed board pocket
    drawMesh(trayMesh_, Mat4::translation(0.0f, -0.36f, 0.0f) * Mat4::scaling(bw + 3.4f, 1.8f, bd + 3.4f),
             0.29f, 0.31f, 0.58f, 1.0f, 1, 1, 1, 1);
    drawMesh(trayMesh_, Mat4::translation(0.0f, -0.26f, 0.0f) * Mat4::scaling(bw + 0.5f, 1.0f, bd + 0.5f),
             0.09f, 0.10f, 0.26f, 1.0f, 1, 1, 1, 1);
    drawMesh(trayMesh_, Mat4::translation(0.0f, -0.18f, 0.0f) * Mat4::scaling(bw + 0.15f, 0.625f, bd + 0.15f),
             0.14f, 0.16f, 0.36f, 1.0f, 1, 1, 1, 1);

    // 2. Stage Despawn Hole
    Vec3 holePos = sim.holeWorldPos();
    float holeScale = unitScale * 0.88f;
    Mat4 holeXform = Mat4::translation(holePos.x, 0.0f, holePos.z) *
                     Mat4::rotationY(elapsed_ * 0.7854f) *
                     Mat4::scaling(holeScale, 1.0f, holeScale);
    drawMesh(holeMesh_, holeXform, 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);

    // 3. Rock-Cave Tunnel Dock Slots (1 draw call each!)
    int cap = clampVal(sim.dockCapacity(), 1, kMaxDockSlots);
    float slotSpacing = sim.dockSlotSpacing();
    float dockStartX = -0.5f * (cap - 1) * slotSpacing;
    float dockZ = halfTrackD + 3.8f;
    float caveScale = clampf(slotSpacing * 0.36f, 1.45f, 2.24f);

    int slotActiveColors[kMaxDockSlots];
    for (int s = 0; s < kMaxDockSlots; ++s) slotActiveColors[s] = -1;
    const auto& units = sim.units();
    for (size_t i = 0; i < units.size(); ++i) {
        const AxolotlUnit& u = units[i];
        int st = static_cast<int>(u.state);
        if (st >= 1 && st <= 4 && u.dockSlot >= 0 && u.dockSlot < cap) {
            slotActiveColors[u.dockSlot] = static_cast<int>(u.colorId);
        }
    }

    int newestSlot = sim.newestSlotIndex();
    float slotPopT = sim.slotPopAnimTimer();
    for (int s = 0; s < cap; ++s) {
        float sx = dockStartX + s * slotSpacing;
        float animMult = 1.0f;
        if (s == newestSlot && slotPopT > 0.0f) {
            float t = 1.0f - clampf(slotPopT / 0.45f, 0.0f, 1.0f);
            animMult = (t < 0.7f) ? lerp(0.15f, 1.18f, t / 0.7f)
                                  : lerp(1.18f, 1.0f, (t - 0.7f) / 0.3f);
        }
        float sc = caveScale * animMult;
        int occColor = slotActiveColors[s];

        float ar = 0.48f, ag = 0.54f, ab = 0.46f;
        float mr = 0.54f, mg = 0.68f, mb = 0.44f;
        if (occColor > 0) {
            const PaletteColor& pc = palette[clampVal(occColor, 0, kPaletteSize - 1)];
            ar = lerp(0.38f, pc.r, 0.85f);
            ag = lerp(0.40f, pc.g, 0.85f);
            ab = lerp(0.44f, pc.b, 0.85f);
            mr = clampf(pc.r * 1.06f, 0.0f, 1.0f);
            mg = clampf(pc.g * 1.06f, 0.0f, 1.0f);
            mb = clampf(pc.b * 1.06f, 0.0f, 1.0f);
        }
        Mat4 caveM = Mat4::translation(sx, 0.0f, dockZ) * Mat4::scaling(sc, sc, sc);
        drawMesh(rockTunnelMesh_, caveM, ar, ag, ab, 1.0f, mr, mg, mb, 1.0f);
    }

    // 4. Supply Queue Bank
    int cols = clampVal(sim.colCount(), 1, kMaxQueues);
    float startX = -0.5f * (cols - 1) * spacing;
    float frontZ = halfTrackD + 8.4f;
    float shufFrac = clampf(sim.shuffleAnimTimer() / 0.42f, 0.0f, 1.0f);
    const auto& queues = sim.queues();
    const auto& stepTimers = sim.queueStepTimers();
    const auto& stepStartRows = sim.queueStepStartRows();

    for (int c = 0; c < cols; ++c) {
        const auto& q = queues[c];
        int visible = std::min<int>(static_cast<int>(q.size()), 3);
        float px = startX + c * spacing;
        float stTimer = stepTimers[c];
        int stRow = stepStartRows[c];
        float stepFrac = clampf(stTimer / 0.22f, 0.0f, 1.0f);

        for (int r = 0; r < visible; ++r) {
            const PodDef& pod = q[r];
            bool isStepping = stepFrac > 0.0f && r >= stRow;
            float shufHop = (shufFrac > 0.0f) ? std::sin(shufFrac * kPi3D) * 2.4f : 0.0f;
            float stepHop = isStepping ? std::sin(stepFrac * kPi3D) * 0.48f : 0.0f;
            float shufSwirlX = (shufFrac > 0.0f) ? std::sin(shufFrac * kPi3D * 2.0f + c * 1.3f + r) * 1.1f : 0.0f;
            float pz = queuePodAnimatedZ(frontZ, r, stTimer, stRow);
            float bob = (r == 0 && pod.freezeCount == 0 && !isStepping) ? 0.08f * std::sin(elapsed_ * 4.0f + c) : 0.0f;
            float handLift = (handModeActive && pod.freezeCount == 0) ? (0.25f + 0.12f * std::sin(elapsed_ * 7.0f + c + r)) : 0.0f;
            float baseRatio = handModeActive ? 0.84f : ((r == 0 && isStepping) ? lerp(0.84f, 0.68f, stepFrac) : ((r == 0) ? 0.84f : 0.68f));
            float scale = baseRatio * unitScale;
            bool showRing = ((r == 0 && c == selectedQueueCol && selectionFlashTimer > 0.0f) ||
                             (handModeActive && pod.freezeCount == 0) ||
                             (superShooterActive && r == 0));
            float dimMult = (handModeActive && pod.freezeCount == 0) ? 1.04f : ((r == 0) ? 1.0f : 0.70f);
            float yawSpin = (shufFrac > 0.0f) ? (kPi3D * 0.5f + shufFrac * kPi3D * 2.0f) : (kPi3D * 0.5f);

            drawAxolotl(
                palette,
                px + shufSwirlX, 0.25f + bob + shufHop + stepHop + handLift, pz,
                yawSpin,
                pod.isQuestion ? -1 : static_cast<int>(pod.colorId),
                scale,
                (pod.freezeCount > 0) ? 0.0f : elapsed_ * 5.0f,
                0.0f,
                showRing, pod.freezeCount, pod.chainId,
                r > 0 && !handModeActive, dimMult, false
            );

            // Golden chain connector beam between visible chained partner pods
            if (pod.chainId > 0) {
                for (int c2 = c + 1; c2 < cols; ++c2) {
                    const auto& q2 = queues[c2];
                    int vis2 = std::min<int>(static_cast<int>(q2.size()), 3);
                    for (int r2 = 0; r2 < vis2; ++r2) {
                        if (q2[r2].chainId == pod.chainId) {
                            float px2 = startX + c2 * spacing;
                            float pz2 = queuePodAnimatedZ(frontZ, r2, stepTimers[c2], stepStartRows[c2]);
                            float dx = px2 - px;
                            float dz = pz2 - pz;
                            float dist = std::sqrt(dx * dx + dz * dz);
                            float yawDeg = std::atan2(dx, dz) * kRadToDeg;
                            emitFxBox((px + px2) * 0.5f, 0.22f, (pz + pz2) * 0.5f,
                                      0.30f, 0.18f, dist, yawDeg, 1.0f, 0.82f, 0.24f);
                        }
                    }
                }
            }
        }
    }

    // 5. Crisp Beveled Voxel Sculpture (1 draw call!)
    if (voxelMesh_.indexCount > 0) {
        bindShaderCommon(true);
        drawMesh(voxelMesh_, Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1, true);
        bindShaderCommon(false);
    }

    // 6. Active Swimming / Snapping / Docked / Diving Axolotls + Tongues
    bool wantShadowDisc = (gpuQuality_ != GpuQuality::FAST);
    for (size_t i = 0; i < units.size(); ++i) {
        const AxolotlUnit& u = units[i];
        if (u.state == UnitState::INACTIVE) continue;
        bool activeHighlight = (u.state == UnitState::SWIMMING || u.state == UnitState::SNAPPING);
        bool drawShadow = wantShadowDisc && (u.state != UnitState::DOCKED);
        drawAxolotl(
            palette,
            u.worldX, u.worldY, u.worldZ,
            u.facingYaw, static_cast<int>(u.colorId), unitScale,
            u.tailPhase, u.chewPulse,
            activeHighlight, 0, 0, false, 1.0f, drawShadow
        );

        if (u.tongue.active) {
            float tNorm = clampf(u.tongue.timer / std::max(0.01f, u.tongue.duration), 0.0f, 1.0f);
            float reach = std::sin(tNorm * kPi3D);
            float sx = u.worldX + std::cos(-u.facingYaw) * 0.55f * unitScale;
            float sy = u.worldY + 0.30f * unitScale;
            float sz = u.worldZ + std::sin(-u.facingYaw) * 0.55f * unitScale;
            float ex = lerp(sx, u.tongue.targetWorldX, reach);
            float ey = lerp(sy, u.tongue.targetWorldY, reach);
            float ez = lerp(sz, u.tongue.targetWorldZ, reach);
            float dx = ex - sx, dy = ey - sy, dz = ez - sz;
            float len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (len > 0.05f) {
                float mx = (sx + ex) * 0.5f;
                float my = (sy + ey) * 0.5f;
                float mz = (sz + ez) * 0.5f;
                float tYaw = std::atan2(dx, dz);
                Mat4 tm = Mat4::translation(mx, my, mz) *
                          Mat4::rotationY(tYaw) *
                          Mat4::scaling(unitScale * 0.62f, unitScale * 0.62f, len);
                drawMesh(tongueMesh_, tm, 1.0f, 0.48f, 0.72f, 1.0f, 1, 1, 1, 1, true);
            }
        }
    }

    // 7. Popping Voxels + Splash Particles (batched into fxMesh_ = 1 draw call!)
    const auto& pops = sim.poppingVoxels();
    for (size_t i = 0; i < pops.size(); ++i) {
        const PoppingVoxel& pv = pops[i];
        if (!pv.active) continue;
        float ageN = clampf(pv.age / std::max(0.01f, pv.duration), 0.0f, 1.0f);
        float shrink = clampf(1.0f - ageN, 0.0f, 1.0f);
        float sc = shrink * shrink * 1.1f;
        float lift = std::sin(ageN * kPi3D) * 1.25f;
        const PaletteColor& pc = palette[clampVal(static_cast<int>(pv.colorId), 0, kPaletteSize - 1)];
        emitFxBox(pv.x, pv.y + lift, pv.z, sc, sc, sc, ageN * 160.0f, pc.r, pc.g, pc.b);
    }

    const auto& parts = sim.particles();
    for (size_t i = 0; i < parts.size(); ++i) {
        const Particle& pt = parts[i];
        if (!pt.active) continue;
        float lifeN = clampf(pt.life / std::max(0.01f, pt.maxLife), 0.0f, 1.0f);
        float sc = pt.size * (1.0f - lifeN * 0.82f);
        const PaletteColor& pc = palette[clampVal(static_cast<int>(pt.colorId), 0, kPaletteSize - 1)];
        emitFxBox(pt.x, pt.y, pt.z, sc, sc, sc, 0.0f, pc.r, pc.g, pc.b);
    }

    if (fxBoxCount_ > 0) {
        glBindBuffer(GL_ARRAY_BUFFER, fxMesh_.vbo);
        glBufferSubData(GL_ARRAY_BUFFER, 0, fxBoxCount_ * kFloatsPerBox * sizeof(float), fxVerts_.data());
        fxMesh_.indexCount = static_cast<GLsizei>(fxBoxCount_ * kIndicesPerBox);
        drawMesh(fxMesh_, Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1, true);
    }

    // 8. Water Ripples
    const auto& ripples = sim.ripples();
    for (size_t i = 0; i < ripples.size(); ++i) {
        const WaterRipple& rp = ripples[i];
        if (!rp.active) continue;
        float ageN = clampf(rp.age / std::max(0.01f, rp.maxAge), 0.0f, 1.0f);
        float rad = (0.35f + ageN * rp.maxRadius) * unitScale;
        Mat4 rm = Mat4::translation(rp.x, -0.06f, rp.z) * Mat4::scaling(rad, 1.0f, rad);
        drawMesh(rippleRingMesh_, rm, 0.62f, 0.86f, 1.0f, 1.0f, 1, 1, 1, 1, false);
    }

    glDisableVertexAttribArray(attrPos_);
    glDisableVertexAttribArray(attrNormal_);
    glDisableVertexAttribArray(attrColor_);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
}

}  // namespace axolotl
