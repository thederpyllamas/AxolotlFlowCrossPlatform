#include "SpriteBatch2D.hpp"
#include "MetalContext.hpp"
#include "PngLoader.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr int kUiTexTarget = 1;
constexpr int kFontTexTarget = 2;
constexpr int kMetalRingSize = 24;

id<MTLTexture> uploadMetalTexture(id<MTLDevice> dev, const uint8_t* pngData, size_t len) {
    PngImage img;
    if (!dev || !decodePngFromMemory(pngData, len, img)) return nil;

    MTLTextureDescriptor* desc =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                           width:static_cast<NSUInteger>(img.width)
                                                          height:static_cast<NSUInteger>(img.height)
                                                       mipmapped:NO];
    desc.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> tex = [dev newTextureWithDescriptor:desc];
    if (!tex) return nil;

    MTLRegion region = MTLRegionMake2D(0, 0, static_cast<NSUInteger>(img.width), static_cast<NSUInteger>(img.height));
    [tex replaceRegion:region
           mipmapLevel:0
             withBytes:img.rgba.data()
           bytesPerRow:static_cast<NSUInteger>(img.width) * 4u];
    return tex;
}

}  // namespace

struct SpriteBatch2D::BackendData {
    id<MTLRenderPipelineState> pso = nil;
    id<MTLTexture> uiTex = nil;
    id<MTLTexture> fontTex = nil;
    id<MTLBuffer> vboRing[kMetalRingSize]{};
    id<MTLBuffer> ibo = nil;
    int vboCursor = 0;
};

SpriteBatch2D::SpriteBatch2D() : backend_(new BackendData()) {}
SpriteBatch2D::~SpriteBatch2D() { shutdown(); }

bool SpriteBatch2D::init(const uint8_t* uiPng, size_t uiLen, const uint8_t* fontPng, size_t fontLen) {
    MetalContext& ctx = MetalContext::shared();
    id<MTLDevice> dev = ctx.device();
    id<MTLLibrary> lib = ctx.shaderLibrary();
    if (!dev || !lib) return false;

    MTLVertexDescriptor* vdesc = [[MTLVertexDescriptor alloc] init];
    vdesc.attributes[0].format = MTLVertexFormatFloat2;
    vdesc.attributes[0].offset = 0;
    vdesc.attributes[0].bufferIndex = 0;

    vdesc.attributes[1].format = MTLVertexFormatFloat2;
    vdesc.attributes[1].offset = 8;
    vdesc.attributes[1].bufferIndex = 0;

    vdesc.attributes[2].format = MTLVertexFormatUChar4Normalized;
    vdesc.attributes[2].offset = 16;
    vdesc.attributes[2].bufferIndex = 0;

    vdesc.layouts[0].stride = sizeof(Vert2D);
    vdesc.layouts[0].stepRate = 1;
    vdesc.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;

    id<MTLFunction> vfn = [lib newFunctionWithName:@"vert2D"];
    id<MTLFunction> ffn = [lib newFunctionWithName:@"frag2D"];
    if (!vfn || !ffn) return false;

    MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexDescriptor = vdesc;
    desc.vertexFunction = vfn;
    desc.fragmentFunction = ffn;
    desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
    desc.colorAttachments[0].blendingEnabled = YES;
    desc.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
    desc.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
    desc.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    desc.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorSourceAlpha;
    desc.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    desc.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;

    NSError* err = nil;
    backend_->pso = [dev newRenderPipelineStateWithDescriptor:desc error:&err];
    if (!backend_->pso) {
        NSLog(@"[AxolotlFlow] Failed to build Metal 2D PSO: %@", err);
        return false;
    }

    backend_->uiTex = uploadMetalTexture(dev, uiPng, uiLen);
    backend_->fontTex = uploadMetalTexture(dev, fontPng, fontLen);
    if (!backend_->uiTex || !backend_->fontTex) return false;

    uiVerts_.reserve(kMaxQuads * 4);
    fontVerts_.reserve(kMaxQuads * 4);

    NSUInteger bufBytes = static_cast<NSUInteger>(kMaxQuads) * 4u * sizeof(Vert2D);
    for (int i = 0; i < kMetalRingSize; ++i) {
        backend_->vboRing[i] = [dev newBufferWithLength:bufBytes options:MTLResourceStorageModeShared];
        if (!backend_->vboRing[i]) return false;
    }

    std::vector<uint16_t> idx(kMaxQuads * 6);
    for (int i = 0; i < kMaxQuads; ++i) {
        uint16_t b = static_cast<uint16_t>(i * 4);
        idx[i * 6 + 0] = b;
        idx[i * 6 + 1] = b + 1;
        idx[i * 6 + 2] = b + 2;
        idx[i * 6 + 3] = b;
        idx[i * 6 + 4] = b + 2;
        idx[i * 6 + 5] = b + 3;
    }
    backend_->ibo = [dev newBufferWithBytes:idx.data()
                                     length:idx.size() * sizeof(uint16_t)
                                    options:MTLResourceStorageModeShared];
    return backend_->ibo != nil;
}

void SpriteBatch2D::shutdown() {
    if (!backend_) return;
    backend_->pso = nil;
    backend_->uiTex = nil;
    backend_->fontTex = nil;
    for (int i = 0; i < kMetalRingSize; ++i) {
        backend_->vboRing[i] = nil;
    }
    backend_->ibo = nil;
}

void SpriteBatch2D::begin(int screenW, int screenH) {
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);
    drawCalls_ = 0;
    activeTexKind_ = 0;
    uiVerts_.clear();
    fontVerts_.clear();
    proj_ = Mat4::ortho(0.0f, static_cast<float>(screenW_), 0.0f, static_cast<float>(screenH_), -1.0f, 1.0f);

    MetalContext& ctx = MetalContext::shared();
    id<MTLRenderCommandEncoder> enc = ctx.currentEncoder();
    if (enc && backend_->pso) {
        [enc setRenderPipelineState:backend_->pso];
        [enc setDepthStencilState:ctx.depthState2D()];
        [enc setCullMode:MTLCullModeNone];
        MTLScissorRect fullRect{
            0, 0,
            static_cast<NSUInteger>(ctx.drawableWidth()),
            static_cast<NSUInteger>(ctx.drawableHeight())
        };
        [enc setScissorRect:fullRect];
    }
}

void SpriteBatch2D::flushVerts(std::vector<Vert2D>& verts, int texKind) {
    if (verts.empty() || !backend_->pso) return;

    MetalContext& ctx = MetalContext::shared();
    id<MTLRenderCommandEncoder> enc = ctx.currentEncoder();
    if (!enc) {
        verts.clear();
        return;
    }

    id<MTLTexture> tex = (texKind == kFontTexTarget) ? backend_->fontTex : backend_->uiTex;
    if (!tex) {
        verts.clear();
        return;
    }

    int slot = backend_->vboCursor;
    backend_->vboCursor = (backend_->vboCursor + 1) % kMetalRingSize;
    id<MTLBuffer> vbo = backend_->vboRing[slot];

    size_t maxVerts = static_cast<size_t>(kMaxQuads) * 4u;
    size_t copyVerts = std::min(verts.size(), maxVerts);
    std::memcpy([vbo contents], verts.data(), copyVerts * sizeof(Vert2D));

    if (activeTexKind_ != texKind) {
        activeTexKind_ = texKind;
        [enc setFragmentTexture:tex atIndex:0];
    }
    [enc setVertexBuffer:vbo offset:0 atIndex:0];
    [enc setVertexBytes:proj_.m length:sizeof(proj_.m) atIndex:1];

    int quadCount = static_cast<int>(copyVerts / 4u);
    if (quadCount > 0) {
        [enc drawIndexedPrimitives:MTLPrimitiveTypeTriangle
                        indexCount:static_cast<NSUInteger>(quadCount * 6)
                         indexType:MTLIndexTypeUInt16
                       indexBuffer:backend_->ibo
                 indexBufferOffset:0];
        ++drawCalls_;
    }

    verts.clear();
}

void SpriteBatch2D::flush() {
    flushVerts(uiVerts_, kUiTexTarget);
    flushVerts(fontVerts_, kFontTexTarget);
}

void SpriteBatch2D::end() {
    flush();
    activeTexKind_ = 0;
}

void SpriteBatch2D::setScissor(bool enabled, float x, float y, float w, float h) {
    flush();
    MetalContext& ctx = MetalContext::shared();
    id<MTLRenderCommandEncoder> enc = ctx.currentEncoder();
    if (!enc) return;

    int dw = ctx.drawableWidth();
    int dh = ctx.drawableHeight();
    if (!enabled) {
        [enc setScissorRect:MTLScissorRect{0, 0, static_cast<NSUInteger>(dw), static_cast<NSUInteger>(dh)}];
        return;
    }

    // Convert OpenGL bottom-up scissor rect to Metal top-down drawable coords and clamp strictly to bounds.
    int x0 = std::max(0, static_cast<int>(std::floor(x)));
    int x1 = std::min(dw, static_cast<int>(std::ceil(x + w)));
    int topY = dh - static_cast<int>(std::ceil(y + h));
    int botY = dh - static_cast<int>(std::floor(y));
    int y0 = std::max(0, topY);
    int y1 = std::min(dh, botY);

    NSUInteger rw = static_cast<NSUInteger>(std::max(1, x1 - x0));
    NSUInteger rh = static_cast<NSUInteger>(std::max(1, y1 - y0));
    if (x0 >= dw) { x0 = dw - 1; rw = 1; }
    if (y0 >= dh) { y0 = dh - 1; rh = 1; }
    if (x0 + static_cast<int>(rw) > dw) rw = static_cast<NSUInteger>(dw - x0);
    if (y0 + static_cast<int>(rh) > dh) rh = static_cast<NSUInteger>(dh - y0);

    [enc setScissorRect:MTLScissorRect{
        static_cast<NSUInteger>(x0),
        static_cast<NSUInteger>(y0),
        rw, rh
    }];
}

void SpriteBatch2D::pushQuadTo(std::vector<Vert2D>& dst, float x0, float y0, float x1, float y1,
                               float u0, float v0, float u1, float v1, uint32_t abgr, int texKindForOverflow) {
    if (dst.size() / 4 >= static_cast<size_t>(kMaxQuads)) {
        flushVerts(dst, texKindForOverflow);
    }
    dst.push_back(Vert2D{x0, y0, u0, v1, abgr});
    dst.push_back(Vert2D{x1, y0, u1, v1, abgr});
    dst.push_back(Vert2D{x1, y1, u1, v0, abgr});
    dst.push_back(Vert2D{x0, y1, u0, v0, abgr});
}

}  // namespace axolotl

#include "SpriteBatch2DCommon.inl"
