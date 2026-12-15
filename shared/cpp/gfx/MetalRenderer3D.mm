#include "Renderer3D.hpp"
#include "MetalContext.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr float kPi3D = 3.1415926535f;
constexpr float kRadToDeg = 180.0f / kPi3D;
constexpr int kRingSlots = 4;

struct MetalUniforms3D {
    float mvp[16];
    float model[16];
    float tint[4];
    float accentTint[4];
    float ambient[4];
    float lightDir0[4];
    float lightCol0[4];
    float lightDir1[4];
    float lightCol1[4];
};

struct MetalMesh {
    id<MTLBuffer> vbo = nil;
    id<MTLBuffer> ibo = nil;
    NSUInteger indexCount = 0;
};

inline Mat4 fastTrsMat4(float tx, float ty, float tz, float yawRad, float sx, float sy, float sz) {
    Mat4 r;
    float c = (yawRad == 0.0f) ? 1.0f : std::cos(yawRad);
    float s = (yawRad == 0.0f) ? 0.0f : std::sin(yawRad);
    r.m[0] = c * sx;  r.m[1] = 0.0f; r.m[2] = -s * sx; r.m[3] = 0.0f;
    r.m[4] = 0.0f;    r.m[5] = sy;   r.m[6] = 0.0f;    r.m[7] = 0.0f;
    r.m[8] = s * sz;  r.m[9] = 0.0f; r.m[10] = c * sz; r.m[11] = 0.0f;
    r.m[12] = tx;     r.m[13] = ty;  r.m[14] = tz;     r.m[15] = 1.0f;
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

bool createStaticMetalMesh(id<MTLDevice> device, MetalMesh& out, const StaticMeshData& data) {
    if (!device || data.vertices.empty() || data.indices.empty()) return false;
    out.vbo = [device newBufferWithBytes:data.vertices.data()
                                  length:data.vertices.size() * sizeof(float)
                                 options:MTLResourceStorageModeShared];
    out.ibo = [device newBufferWithBytes:data.indices.data()
                                  length:data.indices.size() * sizeof(uint16_t)
                                 options:MTLResourceStorageModeShared];
    out.indexCount = static_cast<NSUInteger>(data.indices.size());
    return out.vbo != nil && out.ibo != nil;
}

}  // namespace

struct Renderer3D::BackendData {
    id<MTLRenderPipelineState> psoLit = nil;
    id<MTLRenderPipelineState> psoUnlit = nil;
    id<MTLRenderPipelineState> psoUnlitBlend = nil;
    int activeKind = 0;  // 0=none, 1=lit, 2=unlit, 3=unlitBlend

    MetalMesh trayMesh;
    float cachedTrayW = -1.0f;
    float cachedTrayD = -1.0f;
    MetalMesh holeMesh;
    MetalMesh lilyPadMesh;
    MetalMesh axolotlMesh;
    MetalMesh unitBoxMesh;
    MetalMesh tongueMesh;
    MetalMesh selectRingMesh;

    id<MTLBuffer> voxelVbo[kRingSlots]{};
    id<MTLBuffer> voxelIbo[kRingSlots]{};
    int activeVoxelSlot = 0;
    NSUInteger voxelIndexCount = 0;

    id<MTLBuffer> fxVbo[MetalContext::kMaxFramesInFlight]{};
    id<MTLBuffer> fxIbo = nil;

    MetalUniforms3D uniforms{};
};

Renderer3D::Renderer3D() : backend_(new BackendData()) {}
Renderer3D::~Renderer3D() { shutdown(); }

bool Renderer3D::init() {
    MetalContext& ctx = MetalContext::shared();
    id<MTLDevice> dev = ctx.device();
    id<MTLLibrary> lib = ctx.shaderLibrary();
    if (!dev || !lib) return false;

    MTLVertexDescriptor* vdesc = [[MTLVertexDescriptor alloc] init];
    vdesc.attributes[0].format = MTLVertexFormatFloat3;
    vdesc.attributes[0].offset = 0;
    vdesc.attributes[0].bufferIndex = 0;

    vdesc.attributes[1].format = MTLVertexFormatFloat3;
    vdesc.attributes[1].offset = 12;
    vdesc.attributes[1].bufferIndex = 0;

    vdesc.attributes[2].format = MTLVertexFormatUChar4Normalized;
    vdesc.attributes[2].offset = 24;
    vdesc.attributes[2].bufferIndex = 0;

    vdesc.layouts[0].stride = kFloatsPerVert * sizeof(float);
    vdesc.layouts[0].stepRate = 1;
    vdesc.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;

    id<MTLFunction> fFrag = [lib newFunctionWithName:@"frag3D"];
    id<MTLFunction> fLit = [lib newFunctionWithName:@"vert3DLit"];
    id<MTLFunction> fUnlit = [lib newFunctionWithName:@"vert3DUnlit"];
    if (!fFrag || !fLit || !fUnlit) return false;

    NSError* err = nil;
    MTLRenderPipelineDescriptor* pDesc = [[MTLRenderPipelineDescriptor alloc] init];
    pDesc.vertexDescriptor = vdesc;
    pDesc.fragmentFunction = fFrag;
    pDesc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    pDesc.colorAttachments[0].blendingEnabled = NO;
    pDesc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;

    pDesc.vertexFunction = fLit;
    backend_->psoLit = [dev newRenderPipelineStateWithDescriptor:pDesc error:&err];
    if (!backend_->psoLit) {
        NSLog(@"[AxolotlFlow] Failed to build Metal lit PSO: %@", err);
        return false;
    }

    pDesc.vertexFunction = fUnlit;
    backend_->psoUnlit = [dev newRenderPipelineStateWithDescriptor:pDesc error:&err];
    if (!backend_->psoUnlit) {
        NSLog(@"[AxolotlFlow] Failed to build Metal unlit PSO: %@", err);
        return false;
    }

    pDesc.colorAttachments[0].blendingEnabled = YES;
    pDesc.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
    pDesc.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
    pDesc.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    pDesc.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    pDesc.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
    pDesc.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    backend_->psoUnlitBlend = [dev newRenderPipelineStateWithDescriptor:pDesc error:&err];
    if (!backend_->psoUnlitBlend) {
        NSLog(@"[AxolotlFlow] Failed to build Metal blended unlit PSO: %@", err);
        return false;
    }

    StaticMeshData tmp;
    AxolotlMeshBuilder::buildHole(tmp);
    createStaticMetalMesh(dev, backend_->holeMesh, tmp);

    AxolotlMeshBuilder::buildLilyPad(tmp);
    createStaticMetalMesh(dev, backend_->lilyPadMesh, tmp);

    AxolotlMeshBuilder::buildAxolotl(tmp);
    createStaticMetalMesh(dev, backend_->axolotlMesh, tmp);

    AxolotlMeshBuilder::buildUnitBox(tmp, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMetalMesh(dev, backend_->unitBoxMesh, tmp);

    AxolotlMeshBuilder::buildUnitBox(tmp, 0.28f, 0.18f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMetalMesh(dev, backend_->tongueMesh, tmp);

    AxolotlMeshBuilder::buildCylinder(tmp, 3.0f, 0.14f, 3.0f, 14, 1.0f, 1.0f, 1.0f, 1.0f);
    createStaticMetalMesh(dev, backend_->selectRingMesh, tmp);

    for (int i = 0; i < kRingSlots; ++i) {
        backend_->voxelVbo[i] = [dev newBufferWithLength:kMaxMeshVerts * kFloatsPerVert * sizeof(float)
                                                 options:MTLResourceStorageModeShared];
        backend_->voxelIbo[i] = [dev newBufferWithLength:kMaxMeshIndices * sizeof(uint16_t)
                                                 options:MTLResourceStorageModeShared];
    }
    backend_->voxelIndexCount = 0;

    fxVerts_.resize(kMaxFxBoxes * kFloatsPerBox, 0.0f);
    for (int i = 0; i < MetalContext::kMaxFramesInFlight; ++i) {
        backend_->fxVbo[i] = [dev newBufferWithLength:fxVerts_.size() * sizeof(float)
                                              options:MTLResourceStorageModeShared];
    }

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
    backend_->fxIbo = [dev newBufferWithBytes:staticFxIdx.data()
                                       length:staticFxIdx.size() * sizeof(uint16_t)
                                      options:MTLResourceStorageModeShared];

    backend_->cachedTrayW = -1.0f;
    backend_->cachedTrayD = -1.0f;
    return true;
}

void Renderer3D::shutdown() {
    if (!backend_) return;
    backend_->psoLit = nil;
    backend_->psoUnlit = nil;
    backend_->psoUnlitBlend = nil;
    backend_->trayMesh = MetalMesh{};
    backend_->holeMesh = MetalMesh{};
    backend_->lilyPadMesh = MetalMesh{};
    backend_->axolotlMesh = MetalMesh{};
    backend_->unitBoxMesh = MetalMesh{};
    backend_->tongueMesh = MetalMesh{};
    backend_->selectRingMesh = MetalMesh{};
    for (int i = 0; i < kRingSlots; ++i) {
        backend_->voxelVbo[i] = nil;
        backend_->voxelIbo[i] = nil;
    }
    for (int i = 0; i < MetalContext::kMaxFramesInFlight; ++i) {
        backend_->fxVbo[i] = nil;
    }
    backend_->fxIbo = nil;
    backend_->voxelIndexCount = 0;
    backend_->cachedTrayW = -1.0f;
    backend_->cachedTrayD = -1.0f;
}

void Renderer3D::renderBackdropOnly(int screenW, int screenH) {
    (void)screenW;
    (void)screenH;
    drawCalls_ = 0;
    MetalContext::shared().beginRenderPass(0.14f, 0.16f, 0.38f, 1.0f);
}

void Renderer3D::syncVoxelMeshIfDirty(GameSimulation& sim) {
    sim.setVoxelHalfXZ(desiredVoxelHalfXZ_);
    if (!sim.rebuildVoxelMeshIfDirty(voxelVerts_, voxelIndices_)) return;
    if (voxelIndices_.empty() || voxelVerts_.empty()) {
        backend_->voxelIndexCount = 0;
        return;
    }
    int slot = (backend_->activeVoxelSlot + 1) % kRingSlots;
    backend_->activeVoxelSlot = slot;
    size_t vBytes = std::min(voxelVerts_.size() * sizeof(float),
                             static_cast<size_t>(kMaxMeshVerts * kFloatsPerVert * sizeof(float)));
    size_t iBytes = std::min(voxelIndices_.size() * sizeof(int16_t),
                             static_cast<size_t>(kMaxMeshIndices * sizeof(uint16_t)));
    std::memcpy([backend_->voxelVbo[slot] contents], voxelVerts_.data(), vBytes);
    std::memcpy([backend_->voxelIbo[slot] contents], voxelIndices_.data(), iBytes);
    backend_->voxelIndexCount = static_cast<NSUInteger>(iBytes / sizeof(uint16_t));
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
    (void)screenW;
    (void)screenH;
    elapsed_ += dt;
    drawCalls_ = 0;
    fxBoxCount_ = 0;
    backend_->activeKind = 0;

    MetalContext& ctx = MetalContext::shared();
    id<MTLDevice> dev = ctx.device();
    id<MTLRenderCommandEncoder> enc = ctx.beginRenderPass(0.17f, 0.18f, 0.42f, 1.0f);
    if (!enc || !backend_->psoLit || !backend_->psoUnlit) return;

    [enc setDepthStencilState:ctx.depthState3D()];
    [enc setFrontFacingWinding:MTLWindingCounterClockwise];
    [enc setCullMode:MTLCullModeBack];

    auto useLit = [&]() {
        if (backend_->activeKind != 1) {
            [enc setRenderPipelineState:backend_->psoLit];
            backend_->activeKind = 1;
        }
    };
    auto useUnlit = [&](bool blend) {
        int want = blend ? 3 : 2;
        if (backend_->activeKind != want) {
            [enc setRenderPipelineState:(blend ? backend_->psoUnlitBlend : backend_->psoUnlit)];
            backend_->activeKind = want;
        }
    };
    auto setLights = [&](bool isVoxelLight) {
        MetalUniforms3D& u = backend_->uniforms;
        if (isVoxelLight) {
            Vec3 d0 = Vec3(-0.25f, -1.0f, -0.35f).normalized();
            u.ambient[0] = 0.84f; u.ambient[1] = 0.84f; u.ambient[2] = 0.86f; u.ambient[3] = 0.0f;
            u.lightDir0[0] = d0.x; u.lightDir0[1] = d0.y; u.lightDir0[2] = d0.z; u.lightDir0[3] = 0.0f;
            u.lightCol0[0] = 0.24f; u.lightCol0[1] = 0.24f; u.lightCol0[2] = 0.22f; u.lightCol0[3] = 0.0f;
            u.lightDir1[0] = 0.0f; u.lightDir1[1] = -1.0f; u.lightDir1[2] = 0.0f; u.lightDir1[3] = 0.0f;
            u.lightCol1[0] = 0.0f; u.lightCol1[1] = 0.0f; u.lightCol1[2] = 0.0f; u.lightCol1[3] = 0.0f;
        } else {
            Vec3 d0 = Vec3(-0.28f, -1.0f, -0.45f).normalized();
            Vec3 d1 = Vec3(0.35f, -0.8f, -0.45f).normalized();
            u.ambient[0] = 0.78f; u.ambient[1] = 0.78f; u.ambient[2] = 0.81f; u.ambient[3] = 0.0f;
            u.lightDir0[0] = d0.x; u.lightDir0[1] = d0.y; u.lightDir0[2] = d0.z; u.lightDir0[3] = 0.0f;
            u.lightCol0[0] = 0.42f; u.lightCol0[1] = 0.42f; u.lightCol0[2] = 0.40f; u.lightCol0[3] = 0.0f;
            u.lightDir1[0] = d1.x; u.lightDir1[1] = d1.y; u.lightDir1[2] = d1.z; u.lightDir1[3] = 0.0f;
            u.lightCol1[0] = 0.26f; u.lightCol1[1] = 0.25f; u.lightCol1[2] = 0.26f; u.lightCol1[3] = 0.0f;
        }
    };
    auto drawBuffersLit = [&](id<MTLBuffer> vbo, id<MTLBuffer> ibo, NSUInteger idxCount, const Mat4& model,
                              float r, float g, float b, float a,
                              float ar, float ag, float ab, float aa) {
        if (!vbo || !ibo || idxCount == 0) return;
        useLit();
        Mat4 mvp = camera_.combined * model;
        MetalUniforms3D& u = backend_->uniforms;
        std::memcpy(u.mvp, mvp.m, sizeof(u.mvp));
        std::memcpy(u.model, model.m, sizeof(u.model));
        u.tint[0] = r; u.tint[1] = g; u.tint[2] = b; u.tint[3] = a;
        u.accentTint[0] = ar; u.accentTint[1] = ag; u.accentTint[2] = ab; u.accentTint[3] = aa;
        [enc setVertexBuffer:vbo offset:0 atIndex:0];
        [enc setVertexBytes:&u length:sizeof(u) atIndex:1];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                        indexCount:idxCount
                         indexType:MTLIndexTypeUInt16
                       indexBuffer:ibo
                 indexBufferOffset:0];
        ++drawCalls_;
    };
    auto drawMeshLit = [&](const MetalMesh& m, const Mat4& model,
                           float r, float g, float b, float a,
                           float ar, float ag, float ab, float aa) {
        drawBuffersLit(m.vbo, m.ibo, m.indexCount, model, r, g, b, a, ar, ag, ab, aa);
    };
    auto drawMeshUnlit = [&](const MetalMesh& m, const Mat4& model,
                             float r, float g, float b, float a,
                             float ar, float ag, float ab, float aa) {
        if (!m.vbo || !m.ibo || m.indexCount == 0) return;
        useUnlit(a < 0.995f);
        Mat4 mvp = camera_.combined * model;
        MetalUniforms3D& u = backend_->uniforms;
        std::memcpy(u.mvp, mvp.m, sizeof(u.mvp));
        u.tint[0] = r; u.tint[1] = g; u.tint[2] = b; u.tint[3] = a;
        u.accentTint[0] = ar; u.accentTint[1] = ag; u.accentTint[2] = ab; u.accentTint[3] = aa;
        [enc setVertexBuffer:m.vbo offset:0 atIndex:0];
        [enc setVertexBytes:&u length:sizeof(u) atIndex:1];
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                        indexCount:m.indexCount
                         indexType:MTLIndexTypeUInt16
                       indexBuffer:m.ibo
                 indexBufferOffset:0];
        ++drawCalls_;
    };

    float bw = static_cast<float>(sim.boardWidth());
    float bd = static_cast<float>(sim.boardDepth());
    float halfTrackD = bd * 0.5f + 2.0f;
    float spacing = sim.laneSpacing();
    float unitScale = clampf(spacing / 2.85f, 1.35f, 2.15f);
    const auto& palette = sim.palette();

    if (!backend_->trayMesh.vbo || backend_->cachedTrayW != bw || backend_->cachedTrayD != bd) {
        backend_->cachedTrayW = bw;
        backend_->cachedTrayD = bd;
        StaticMeshData trayData;
        AxolotlMeshBuilder::buildMergedTray(trayData, bw, bd);
        createStaticMetalMesh(dev, backend_->trayMesh, trayData);
    }

    setLights(false);
    drawMeshLit(backend_->trayMesh, Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);

    Vec3 holePos = sim.holeWorldPos();
    float holeScale = unitScale * 0.88f;
    Mat4 holeXform = fastTrsMat4(holePos.x, 0.0f, holePos.z, elapsed_ * 0.7854f, holeScale, 1.0f, holeScale);
    drawMeshLit(backend_->holeMesh, holeXform, 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);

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
        drawMeshLit(backend_->lilyPadMesh, padM, ar, ag, ab, 1.0f, mr, mg, mb, 1.0f);
    }

    if (backend_->voxelIndexCount > 0) {
        setLights(true);
        int vs = backend_->activeVoxelSlot;
        drawBuffersLit(backend_->voxelVbo[vs], backend_->voxelIbo[vs], backend_->voxelIndexCount,
                       Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);
    }

    PendingAxolotlOverlay overlays[48];
    int overlayCount = 0;
    PendingFadingAxolotl fadingAxolotls[kMaxQueues];
    int fadingCount = 0;
    PendingTongue tongues[kMaxAxolotls];
    int tongueCount = 0;

    auto drawAxolotl = [&](float x, float y, float z, float yawRad, int colorId, float scale,
                           float tailPhase, float chewPulse, bool dimmed, float multOverride, float alpha) {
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
        drawMeshUnlit(backend_->axolotlMesh, mBody, bodyR, bodyG, bodyB, alpha, gillR, gillG, gillB, alpha);
    };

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
                drawAxolotl(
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
        drawAxolotl(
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

    for (int i = 0; i < fadingCount; ++i) {
        const PendingFadingAxolotl& fa = fadingAxolotls[i];
        drawAxolotl(
            fa.x, fa.y, fa.z,
            fa.yawRad, fa.colorId, fa.scale,
            fa.tailPhase, 0.0f,
            fa.dimmed, fa.multOverride, fa.alpha
        );
    }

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

    if (overlayCount > 0 || tongueCount > 0 || fxBoxCount_ > 0) {
        setLights(false);

        for (int i = 0; i < overlayCount; ++i) {
            const PendingAxolotlOverlay& ov = overlays[i];
            if (ov.ring) {
                Mat4 mRing = fastTrsMat4(ov.x, ov.y - 0.14f, ov.z, 0.0f, ov.scale * 0.68f, 1.0f, ov.scale * 0.68f);
                drawMeshLit(backend_->selectRingMesh, mRing, 1.0f, 0.96f, 0.52f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
            }
            if (ov.freezeCount > 0) {
                float iceSize = ov.scale * 1.45f;
                Mat4 mIce = fastTrsMat4(ov.x, ov.y + 0.30f * ov.scale, ov.z, 0.0f, iceSize, iceSize * 0.65f, iceSize);
                drawMeshLit(backend_->unitBoxMesh, mIce, 0.55f, 0.90f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
            }
            if (ov.chainId > 0) {
                Mat4 mChain = fastTrsMat4(ov.x, ov.y - 0.10f, ov.z, 0.0f, ov.scale * 1.48f, 0.16f, ov.scale * 1.48f);
                drawMeshLit(backend_->unitBoxMesh, mChain, 1.0f, 0.82f, 0.22f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f);
            }
        }

        for (int i = 0; i < tongueCount; ++i) {
            drawMeshLit(backend_->tongueMesh, tongues[i].model, 1.0f, 0.48f, 0.72f, 1.0f, 1, 1, 1, 1);
        }

        if (fxBoxCount_ > 0) {
            int fSlot = ctx.frameSlot();
            std::memcpy([backend_->fxVbo[fSlot] contents], fxVerts_.data(),
                        static_cast<size_t>(fxBoxCount_ * kFloatsPerBox) * sizeof(float));
            drawBuffersLit(backend_->fxVbo[fSlot], backend_->fxIbo,
                           static_cast<NSUInteger>(fxBoxCount_ * kIndicesPerBox),
                           Mat4::identity(), 1.0f, 1.0f, 1.0f, 1.0f, 1, 1, 1, 1);
        }
    }
}

}  // namespace axolotl

#include "Renderer3DCommon.inl"
