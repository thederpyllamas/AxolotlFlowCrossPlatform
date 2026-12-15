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

inline Mat4 fastTrsMat4(float tx, float ty, float tz, float yawRad, float sx, float sy, float sz) {
    Mat4 r;
    float c = (yawRad == 0.0f) ? 1.0f : std::cos(yawRad);
    float s = (yawRad == 0.0f) ? 0.0f : std::sin(yawRad);
    r.m[0] = c * sx;
    r.m[1] = 0.0f;
    r.m[2] = -s * sx;
    r.m[3] = 0.0f;

    r.m[4] = 0.0f;
    r.m[5] = sy;
    r.m[6] = 0.0f;
    r.m[7] = 0.0f;

    r.m[8] = s * sz;
    r.m[9] = 0.0f;
    r.m[10] = c * sz;
    r.m[11] = 0.0f;

    r.m[12] = tx;
    r.m[13] = ty;
    r.m[14] = tz;
    r.m[15] = 1.0f;
    return r;
}

struct PendingAxolotlOverlay {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float scale = 1.0f;
    bool ring = false;
    int freezeCount = 0;
    int chainId = 0;
    float alpha = 1.0f;
};

struct PendingFadingAxolotl {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yawRad = 0.0f;
    int colorId = 1;
    float scale = 1.0f;
    float tailPhase = 0.0f;
    bool dimmed = false;
    float multOverride = 1.0f;
    float alpha = 1.0f;
};

struct PendingTongue {
    Mat4 model;
};

}  // namespace

Renderer3D::Renderer3D() = default;
Renderer3D::~Renderer3D() = default;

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

void Renderer3D::ensureTrayMesh(float bw, float bd) {
    if (trayMesh_.vbo && cachedTrayW_ == bw && cachedTrayD_ == bd) return;
    cachedTrayW_ = bw;
    cachedTrayD_ = bd;
    StaticMeshData trayData;
    AxolotlMeshBuilder::buildMergedTray(trayData, bw, bd);
    if (!trayMesh_.vbo) {
        glGenBuffers(1, &trayMesh_.vbo);
        glGenBuffers(1, &trayMesh_.ibo);
    }
    glBindBuffer(GL_ARRAY_BUFFER, trayMesh_.vbo);
    glBufferData(GL_ARRAY_BUFFER, trayData.vertices.size() * sizeof(float), trayData.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, trayMesh_.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, trayData.indices.size() * sizeof(uint16_t), trayData.indices.data(), GL_STATIC_DRAW);
    trayMesh_.indexCount = static_cast<GLsizei>(trayData.indices.size());
    boundVbo_ = 0;
    boundIbo_ = 0;
}

bool Renderer3D::init() {

    {
        GLuint vs = compileShader3D(GL_VERTEX_SHADER, getVert3DShader());
        GLuint fs = compileShader3D(GL_FRAGMENT_SHADER, getFrag3DShader());
        if (!vs || !fs) return false;

        programLit_ = glCreateProgram();
        glAttachShader(programLit_, vs);
        glAttachShader(programLit_, fs);
        glBindAttribLocation(programLit_, 0, "aPos");
        glBindAttribLocation(programLit_, 1, "aColor");
        glBindAttribLocation(programLit_, 2, "aNormal");
        glLinkProgram(programLit_);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = 0;
        glGetProgramiv(programLit_, GL_LINK_STATUS, &linked);
        if (!linked) {
            glDeleteProgram(programLit_);
            programLit_ = 0;
            return false;
        }

        locMvp_ = glGetUniformLocation(programLit_, "uMvp");
        locModel_ = glGetUniformLocation(programLit_, "uModel");
        locTint_ = glGetUniformLocation(programLit_, "uTint");
        locAccentTint_ = glGetUniformLocation(programLit_, "uAccentTint");
        locAmbient_ = glGetUniformLocation(programLit_, "uAmbient");
        locLightDir0_ = glGetUniformLocation(programLit_, "uLightDir0");
        locLightCol0_ = glGetUniformLocation(programLit_, "uLightCol0");
        locLightDir1_ = glGetUniformLocation(programLit_, "uLightDir1");
        locLightCol1_ = glGetUniformLocation(programLit_, "uLightCol1");
    }

    {
        GLuint vs = compileShader3D(GL_VERTEX_SHADER, getVert3DUnlitShader());
        GLuint fs = compileShader3D(GL_FRAGMENT_SHADER, getFrag3DShader());
        if (!vs || !fs) return false;

        programUnlit_ = glCreateProgram();
        glAttachShader(programUnlit_, vs);
        glAttachShader(programUnlit_, fs);
        glBindAttribLocation(programUnlit_, 0, "aPos");
        glBindAttribLocation(programUnlit_, 1, "aColor");
        glLinkProgram(programUnlit_);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = 0;
        glGetProgramiv(programUnlit_, GL_LINK_STATUS, &linked);
        if (!linked) {
            glDeleteProgram(programUnlit_);
            programUnlit_ = 0;
            return false;
        }

        unlitLocMvp_ = glGetUniformLocation(programUnlit_, "uMvp");
        unlitLocTint_ = glGetUniformLocation(programUnlit_, "uTint");
        unlitLocAccentTint_ = glGetUniformLocation(programUnlit_, "uAccentTint");
    }

    StaticMeshData tmp;
    AxolotlMeshBuilder::buildHole(tmp);
    createStaticMesh(holeMesh_, tmp);

    AxolotlMeshBuilder::buildLilyPad(tmp);
    createStaticMesh(lilyPadMesh_, tmp);

    AxolotlMeshBuilder::buildAxolotl(tmp);
    createStaticMesh(axolotlMesh_, tmp);

    AxolotlMeshBuilder::buildUnitBox(tmp, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(unitBoxMesh_, tmp);

    AxolotlMeshBuilder::buildUnitBox(tmp, 0.28f, 0.18f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(tongueMesh_, tmp);

    AxolotlMeshBuilder::buildCylinder(tmp, 3.0f, 0.14f, 3.0f, 14, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMesh(selectRingMesh_, tmp);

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
    glBufferData(GL_ARRAY_BUFFER, fxVerts_.size() * sizeof(float), nullptr, GL_STREAM_DRAW);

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
    cachedTrayW_ = -1.0f;
    cachedTrayD_ = -1.0f;
    return true;
}

void Renderer3D::shutdown() {
    destroyMesh(trayMesh_);
    destroyMesh(holeMesh_);
    destroyMesh(lilyPadMesh_);
    destroyMesh(axolotlMesh_);
    destroyMesh(unitBoxMesh_);
    destroyMesh(tongueMesh_);
    destroyMesh(selectRingMesh_);
    destroyMesh(voxelMesh_);
    destroyMesh(fxMesh_);
    if (programLit_) {
        glDeleteProgram(programLit_);
        programLit_ = 0;
    }
    if (programUnlit_) {
        glDeleteProgram(programUnlit_);
        programUnlit_ = 0;
    }
    cachedTrayW_ = -1.0f;
    cachedTrayD_ = -1.0f;
}

void Renderer3D::renderBackdropOnly(int screenW, int screenH) {
    drawCalls_ = 0;
    glViewport(0, 0, std::max(1, screenW), std::max(1, screenH));
    glClearColor(0.14f, 0.16f, 0.38f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Renderer3D::syncVoxelMeshIfDirty(GameSimulation& sim) {
    sim.setVoxelHalfXZ(desiredVoxelHalfXZ_);
    if (!sim.rebuildVoxelMeshIfDirty(voxelVerts_, voxelIndices_)) return;
    if (voxelIndices_.empty() || voxelVerts_.empty()) {
        voxelMesh_.indexCount = 0;
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, voxelMesh_.vbo);
    glBufferData(GL_ARRAY_BUFFER, kMaxMeshVerts * kFloatsPerVert * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, voxelVerts_.size() * sizeof(float), voxelVerts_.data());

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, voxelMesh_.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, kMaxMeshIndices * sizeof(uint16_t), nullptr, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, voxelIndices_.size() * sizeof(int16_t), voxelIndices_.data());

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    voxelMesh_.indexCount = static_cast<GLsizei>(voxelIndices_.size());
}

void Renderer3D::useLitProgram() {
    if (activeProgramKind_ == 1) return;
    glUseProgram(programLit_);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    activeProgramKind_ = 1;
    boundVbo_ = 0;
    boundIbo_ = 0;
}

void Renderer3D::useUnlitProgram() {
    if (activeProgramKind_ == 2) return;
    glUseProgram(programUnlit_);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    activeProgramKind_ = 2;
    boundVbo_ = 0;
    boundIbo_ = 0;
}

void Renderer3D::bindShaderCommon(bool isVoxelLight) {
    useLitProgram();
    if (isVoxelLight) {
        Vec3 d0 = Vec3(-0.25f, -1.0f, -0.35f).normalized();
        glUniform3f(locAmbient_, 0.84f, 0.84f, 0.86f);
        glUniform3f(locLightDir0_, d0.x, d0.y, d0.z);
        glUniform3f(locLightCol0_, 0.24f, 0.24f, 0.22f);
        glUniform3f(locLightDir1_, 0.0f, -1.0f, 0.0f);
        glUniform3f(locLightCol1_, 0.0f, 0.0f, 0.0f);
    } else {
        Vec3 d0 = Vec3(-0.28f, -1.0f, -0.45f).normalized();
        Vec3 d1 = Vec3(0.35f, -0.8f, -0.45f).normalized();
        glUniform3f(locAmbient_, 0.78f, 0.78f, 0.81f);
        glUniform3f(locLightDir0_, d0.x, d0.y, d0.z);
        glUniform3f(locLightCol0_, 0.42f, 0.42f, 0.40f);
        glUniform3f(locLightDir1_, d1.x, d1.y, d1.z);
        glUniform3f(locLightCol1_, 0.26f, 0.25f, 0.26f);
    }
}

void Renderer3D::bindMeshBuffers(const GpuMesh& mesh, bool withNormal) {
    const GLsizei stride = kFloatsPerVert * sizeof(float);
    if (boundVbo_ != mesh.vbo) {
        boundVbo_ = mesh.vbo;
        glBindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(0));
        glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<const void*>(24));
        if (withNormal) {
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(12));
        }
    }
    if (boundIbo_ != mesh.ibo) {
        boundIbo_ = mesh.ibo;
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);
    }
}

void Renderer3D::drawMeshLit(const GpuMesh& mesh, const Mat4& model,
                             float r, float g, float b, float a,
                             float ar, float ag, float ab, float aa) {
    if (!mesh.vbo || !mesh.ibo || mesh.indexCount <= 0) return;
    useLitProgram();
    Mat4 mvp = camera_.combined * model;
    glUniformMatrix4fv(locMvp_, 1, GL_FALSE, mvp.m);
    glUniformMatrix4fv(locModel_, 1, GL_FALSE, model.m);
    glUniform4f(locTint_, r, g, b, a);
    glUniform4f(locAccentTint_, ar, ag, ab, aa);

    bindMeshBuffers(mesh, true);
    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_SHORT, nullptr);
    ++drawCalls_;
}

void Renderer3D::drawMeshUnlit(const GpuMesh& mesh, const Mat4& model,
                               float r, float g, float b, float a,
                               float ar, float ag, float ab, float aa) {
    if (!mesh.vbo || !mesh.ibo || mesh.indexCount <= 0) return;
    useUnlitProgram();
    Mat4 mvp = camera_.combined * model;
    glUniformMatrix4fv(unlitLocMvp_, 1, GL_FALSE, mvp.m);
    glUniform4f(unlitLocTint_, r, g, b, a);
    glUniform4f(unlitLocAccentTint_, ar, ag, ab, aa);

    bindMeshBuffers(mesh, false);
    glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_SHORT, nullptr);
    ++drawCalls_;
}

void Renderer3D::drawAxolotlUnlit(
    const std::array<PaletteColor, kPaletteSize>& palette,
    float x, float y, float z,
    float yawRad, int colorId, float scale,
    float tailPhase, float chewPulse,
    bool dimmed, float multOverride, float alpha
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
    float slither1 = std::sin(tailPhase) * 0.10f * scale;

    float b1x = x + rightX * slither1 * 0.35f;
    float b1z = z + rightZ * slither1 * 0.35f;
    Mat4 mBody = fastTrsMat4(b1x, y, b1z, rotRad, scale * squash, scale, scale);
    drawMeshUnlit(axolotlMesh_, mBody, bodyR, bodyG, bodyB, alpha, gillR, gillG, gillB, alpha);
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
    activeProgramKind_ = 0;
    boundVbo_ = 0;
    boundIbo_ = 0;

    glViewport(0, 0, std::max(1, screenW), std::max(1, screenH));
    glClearColor(0.17f, 0.18f, 0.42f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glDisable(GL_BLEND);

    if (!programLit_ || !programUnlit_) return;

    float bw = static_cast<float>(sim.boardWidth());
    float bd = static_cast<float>(sim.boardDepth());
    float halfTrackD = bd * 0.5f + 2.0f;
    float spacing = sim.laneSpacing();
    float unitScale = clampf(spacing / 2.85f, 1.35f, 2.15f);
    const auto& palette = sim.palette();

    ensureTrayMesh(bw, bd);
    bindShaderCommon(false);

    // 1. Merged recessed board pocket (1 draw call)
    drawMeshLit(trayMesh_, Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);

    // 2. Stage Despawn Hole
    Vec3 holePos = sim.holeWorldPos();
    float holeScale = unitScale * 0.88f;
    Mat4 holeXform = fastTrsMat4(holePos.x, 0.0f, holePos.z, elapsed_ * 0.7854f, holeScale, 1.0f, holeScale);
    drawMeshLit(holeMesh_, holeXform, 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);

    // 3. Ground-level Lily Pad Waiting Slots
    int cap = clampVal(sim.dockCapacity(), 1, kMaxDockSlots);
    float slotSpacing = sim.dockSlotSpacing();
    float dockStartX = -0.5f * (cap - 1) * slotSpacing;
    float dockZ = halfTrackD + 3.8f;
    float padScale = clampf(slotSpacing * 0.38f, 1.35f, 2.05f);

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
        float sc = padScale * animMult;
        int occColor = slotActiveColors[s];

        float ar = 0.28f, ag = 0.74f, ab = 0.36f;
        float mr = 0.56f, mg = 0.88f, mb = 0.54f;
        if (occColor > 0) {
            const PaletteColor& pc = palette[clampVal(occColor, 0, kPaletteSize - 1)];
            ar = 0.36f;
            ag = 0.84f;
            ab = 0.42f;
            mr = clampf(pc.r * 1.04f, 0.0f, 1.0f);
            mg = clampf(pc.g * 1.04f, 0.0f, 1.0f);
            mb = clampf(pc.b * 1.04f, 0.0f, 1.0f);
        }
        Mat4 padM = fastTrsMat4(sx, 0.0f, dockZ, 0.0f, sc, 1.0f, sc);
        drawMeshLit(lilyPadMesh_, padM, ar, ag, ab, 1.0f, mr, mg, mb, 1.0f);
    }

    // 4. Crisp Beveled Voxel Sculpture (1 draw call!)
    if (voxelMesh_.indexCount > 0) {
        bindShaderCommon(true);
        drawMeshLit(voxelMesh_, Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);
    }

    // 5. Contiguous Unlit Pass for ALL Queued & Active Axolotls (no program/VBO/attrib thrashing!)
    PendingAxolotlOverlay overlays[48];
    int overlayCount = 0;
    PendingFadingAxolotl fadingAxolotls[kMaxQueues];
    int fadingCount = 0;
    PendingTongue tongues[kMaxAxolotls];
    int tongueCount = 0;

    int cols = clampVal(sim.colCount(), 1, kMaxQueues);
    float startX = 0.0f, frontZ = 0.0f, spacingX = spacing, rowStepZ = 5.6f;
    sim.getQueueLayout(startX, frontZ, spacingX, rowStepZ);
    float shufFrac = clampf(sim.shuffleAnimTimer() / 0.42f, 0.0f, 1.0f);
    const auto& queues = sim.queues();
    const auto& stepTimers = sim.queueStepTimers();
    const auto& stepStartRows = sim.queueStepStartRows();

    for (int c = 0; c < cols; ++c) {
        const auto& q = queues[c];
        int visible = std::min<int>(static_cast<int>(q.size()), 3);
        float px = startX + c * spacingX;
        float stTimer = stepTimers[c];
        int stRow = stepStartRows[c];
        float stepFrac = clampf(stTimer / GameSimulation::kQueueStepDurationSec, 0.0f, 1.0f);

        for (int r = 0; r < visible; ++r) {
            const PodDef& pod = q[r];
            bool isStepping = stepFrac > 0.0f && r >= stRow;
            float shufHop = (shufFrac > 0.0f) ? std::sin(shufFrac * kPi3D) * 2.4f : 0.0f;
            float stepHop = isStepping ? std::sin(stepFrac * kPi3D) * 0.48f : 0.0f;
            float shufSwirlX = (shufFrac > 0.0f) ? std::sin(shufFrac * kPi3D * 2.0f + c * 1.3f + r) * 1.1f : 0.0f;
            float pz = queuePodAnimatedZ(frontZ, r, stTimer, stRow);
            float alpha = queuePodAlpha(r, stTimer, stRow);
            float fadeScale = (alpha < 0.995f) ? lerp(0.80f, 1.0f, alpha) : 1.0f;
            float bob = (r == 0 && pod.freezeCount == 0 && !isStepping) ? 0.08f * std::sin(elapsed_ * 4.0f + c) : 0.0f;
            float handLift = (handModeActive && pod.freezeCount == 0) ? (0.25f + 0.12f * std::sin(elapsed_ * 7.0f + c + r)) : 0.0f;
            float baseRatio = handModeActive ? 0.84f : ((r == 0 && isStepping) ? lerp(0.84f, 0.68f, stepFrac) : ((r == 0) ? 0.84f : 0.68f));
            float scale = baseRatio * unitScale * fadeScale;
            bool showRing = ((r == 0 && c == selectedQueueCol && selectionFlashTimer > 0.0f) ||
                             (handModeActive && pod.freezeCount == 0) ||
                             (superShooterActive && r == 0));
            float dimMult = (handModeActive && pod.freezeCount == 0) ? 1.04f : ((r == 0) ? 1.0f : 0.70f);
            float yawSpin = (shufFrac > 0.0f) ? (kPi3D * 0.5f + shufFrac * kPi3D * 2.0f) : (kPi3D * 0.5f);
            float py = 0.25f + bob + shufHop + stepHop + handLift;
            float finalX = px + shufSwirlX;
            int podColor = pod.isQuestion ? -1 : static_cast<int>(pod.colorId);
            float podTail = (pod.freezeCount > 0) ? 0.0f : elapsed_ * 5.0f;

            if (alpha >= 0.995f) {
                drawAxolotlUnlit(
                    palette,
                    finalX, py, pz,
                    yawSpin,
                    podColor,
                    scale,
                    podTail,
                    0.0f,
                    r > 0 && !handModeActive, dimMult, 1.0f
                );
            } else if (alpha > 0.02f && fadingCount < kMaxQueues) {
                fadingAxolotls[fadingCount++] = PendingFadingAxolotl{
                    finalX, py, pz, yawSpin, podColor, scale, podTail, r > 0 && !handModeActive, dimMult, alpha
                };
            }

            if ((showRing || pod.freezeCount > 0 || pod.chainId > 0) && alpha > 0.10f && overlayCount < 48) {
                overlays[overlayCount++] = PendingAxolotlOverlay{
                    finalX, py, pz, scale, showRing, pod.freezeCount, pod.chainId, alpha
                };
            }

            // Golden chain connector beam between visible chained partner pods
            if (pod.chainId > 0) {
                for (int c2 = c + 1; c2 < cols; ++c2) {
                    const auto& q2 = queues[c2];
                    int vis2 = std::min<int>(static_cast<int>(q2.size()), 3);
                    for (int r2 = 0; r2 < vis2; ++r2) {
                        if (q2[r2].chainId == pod.chainId) {
                            float px2 = startX + c2 * spacingX;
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

    for (size_t i = 0; i < units.size(); ++i) {
        const AxolotlUnit& u = units[i];
        if (u.state == UnitState::INACTIVE) continue;
        bool activeHighlight = (u.state == UnitState::SWIMMING || u.state == UnitState::SNAPPING);
        drawAxolotlUnlit(
            palette,
            u.worldX, u.worldY, u.worldZ,
            u.facingYaw, static_cast<int>(u.colorId), unitScale,
            u.tailPhase, u.chewPulse,
            false, 1.0f, 1.0f
        );

        if (activeHighlight && overlayCount < 48) {
            overlays[overlayCount++] = PendingAxolotlOverlay{
                u.worldX, u.worldY, u.worldZ, unitScale, true, 0, 0, 1.0f
            };
        }

        if (u.tongue.active && tongueCount < kMaxAxolotls) {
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
                tongues[tongueCount++].model = fastTrsMat4(mx, my, mz, tYaw, unitScale * 0.62f, unitScale * 0.62f, len);
            }
        }
    }

    if (fadingCount > 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        for (int i = 0; i < fadingCount; ++i) {
            const PendingFadingAxolotl& fa = fadingAxolotls[i];
            drawAxolotlUnlit(
                palette,
                fa.x, fa.y, fa.z,
                fa.yawRad, fa.colorId, fa.scale,
                fa.tailPhase, 0.0f,
                fa.dimmed, fa.multOverride, fa.alpha
            );
        }
        glDisable(GL_BLEND);
    }

    // 6. Popping Voxels (particles & ripples universally removed)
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

    // 7. Lit Overlays, Tongues, and FX Batch (only bound/executed when needed)
    if (overlayCount > 0 || tongueCount > 0 || fxBoxCount_ > 0) {
        bindShaderCommon(false);

        for (int i = 0; i < overlayCount; ++i) {
            const PendingAxolotlOverlay& ov = overlays[i];
            bool needBlend = (ov.alpha < 0.995f);
            if (needBlend) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            }
            if (ov.ring) {
                Mat4 mRing = fastTrsMat4(ov.x, ov.y - 0.14f, ov.z, 0.0f, ov.scale * 0.68f, 1.0f, ov.scale * 0.68f);
                drawMeshLit(selectRingMesh_, mRing, 1.0f, 0.96f, 0.52f, ov.alpha, 1.0f, 1.0f, 1.0f, ov.alpha);
            }
            if (ov.freezeCount > 0) {
                float iceSize = ov.scale * 1.45f;
                Mat4 mIce = fastTrsMat4(ov.x, ov.y + 0.30f * ov.scale, ov.z, 0.0f, iceSize, iceSize * 0.65f, iceSize);
                drawMeshLit(unitBoxMesh_, mIce, 0.55f, 0.90f, 1.0f, ov.alpha, 1.0f, 1.0f, 1.0f, ov.alpha);
            }
            if (ov.chainId > 0) {
                Mat4 mChain = fastTrsMat4(ov.x, ov.y - 0.10f, ov.z, 0.0f, ov.scale * 1.48f, 0.16f, ov.scale * 1.48f);
                drawMeshLit(unitBoxMesh_, mChain, 1.0f, 0.82f, 0.22f, ov.alpha, 1.0f, 1.0f, 1.0f, ov.alpha);
            }
            if (needBlend) {
                glDisable(GL_BLEND);
            }
        }

        for (int i = 0; i < tongueCount; ++i) {
            drawMeshLit(tongueMesh_, tongues[i].model, 1.0f, 0.48f, 0.72f, 1.0f, 1, 1, 1, 1);
        }

        if (fxBoxCount_ > 0) {
            glBindBuffer(GL_ARRAY_BUFFER, fxMesh_.vbo);
            glBufferData(GL_ARRAY_BUFFER, fxVerts_.size() * sizeof(float), nullptr, GL_STREAM_DRAW);
            glBufferSubData(GL_ARRAY_BUFFER, 0, fxBoxCount_ * kFloatsPerBox * sizeof(float), fxVerts_.data());
            boundVbo_ = 0;
            fxMesh_.indexCount = static_cast<GLsizei>(fxBoxCount_ * kIndicesPerBox);
            drawMeshLit(fxMesh_, Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);
        }
    }

    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
}

}  // namespace axolotl

#include "Renderer3DCommon.inl"
