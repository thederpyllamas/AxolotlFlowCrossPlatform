#include "MetalContext.hpp"

#include <dispatch/dispatch.h>
#include <algorithm>

namespace axolotl {
namespace {

NSString* const kAxolotlMslSource = @R"(
#include <metal_stdlib>
using namespace metal;

struct Vert3DIn {
    float3 aPos    [[attribute(0)]];
    float3 aNormal [[attribute(1)]];
    float4 aColor  [[attribute(2)]];
};

struct Uniforms3D {
    float4x4 uMvp;
    float4x4 uModel;
    float4 uTint;
    float4 uAccentTint;
    float4 uAmbient;
    float4 uLightDir0;
    float4 uLightCol0;
    float4 uLightDir1;
    float4 uLightCol1;
};

struct Varyings3D {
    float4 position [[position]];
    float4 color;
};

vertex Varyings3D vert3DLit(Vert3DIn in [[stage_in]],
                            constant Uniforms3D& u [[buffer(1)]]) {
    Varyings3D out;
    float4 pos = u.uMvp * float4(in.aPos, 1.0);
    pos.z = (pos.z + pos.w) * 0.5;
    out.position = pos;

    float wMain = step(0.75, in.aColor.a);
    float wAcc = step(0.25, in.aColor.a) * (1.0 - wMain);
    float wRaw = 1.0 - wMain - wAcc;
    float3 baseRgb = in.aColor.rgb * (u.uTint.rgb * wMain + u.uAccentTint.rgb * wAcc + float3(wRaw));

    float3 n = normalize((u.uModel * float4(in.aNormal, 0.0)).xyz);
    float d0 = max(dot(n, -u.uLightDir0.xyz), 0.0);
    float d1 = max(dot(n, -u.uLightDir1.xyz), 0.0);
    float3 lit = baseRgb * (u.uAmbient.xyz + u.uLightCol0.xyz * d0 + u.uLightCol1.xyz * d1);
    out.color = float4(clamp(lit, 0.0, 1.0), u.uTint.a);
    return out;
}

vertex Varyings3D vert3DUnlit(Vert3DIn in [[stage_in]],
                              constant Uniforms3D& u [[buffer(1)]]) {
    Varyings3D out;
    float4 pos = u.uMvp * float4(in.aPos, 1.0);
    pos.z = (pos.z + pos.w) * 0.5;
    out.position = pos;

    float wMain = step(0.75, in.aColor.a);
    float wAcc = step(0.25, in.aColor.a) * (1.0 - wMain);
    float wRaw = 1.0 - wMain - wAcc;
    float3 baseRgb = in.aColor.rgb * (u.uTint.rgb * wMain + u.uAccentTint.rgb * wAcc + float3(wRaw));
    out.color = float4(clamp(baseRgb, 0.0, 1.0), u.uTint.a);
    return out;
}

fragment float4 frag3D(Varyings3D in [[stage_in]]) {
    return in.color;
}

struct Vert2DIn {
    float2 aPos   [[attribute(0)]];
    float2 aUv    [[attribute(1)]];
    float4 aColor [[attribute(2)]];
};

struct Uniforms2D {
    float4x4 uProj;
};

struct Varyings2D {
    float4 position [[position]];
    float2 uv;
    float4 color;
};

vertex Varyings2D vert2D(Vert2DIn in [[stage_in]],
                         constant Uniforms2D& u [[buffer(1)]]) {
    Varyings2D out;
    float4 pos = u.uProj * float4(in.aPos, 0.0, 1.0);
    pos.z = (pos.z + pos.w) * 0.5;
    out.position = pos;
    out.uv = in.aUv;
    out.color = in.aColor;
    return out;
}

fragment float4 frag2D(Varyings2D in [[stage_in]],
                       texture2d<float> tex [[texture(0)]]) {
    constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear);
    return tex.sample(s, in.uv) * in.color;
}
)";

}  // namespace

struct MetalContext::Impl {
    __weak CAMetalLayer* layer = nil;
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> commandQueue = nil;
    id<MTLLibrary> library = nil;
    id<MTLDepthStencilState> depthState3D = nil;
    id<MTLDepthStencilState> depthState2D = nil;
    id<MTLTexture> depthTexture = nil;

    dispatch_semaphore_t frameSemaphore = nil;
    id<CAMetalDrawable> currentDrawable = nil;
    id<MTLCommandBuffer> currentCommandBuffer = nil;
    id<MTLRenderCommandEncoder> currentEncoder = nil;

    int drawableW = 1;
    int drawableH = 1;
    int depthW = 0;
    int depthH = 0;
    int frameSlot = 0;
};

MetalContext& MetalContext::shared() {
    static MetalContext instance;
    return instance;
}

MetalContext::MetalContext() : impl_(new Impl()) {
    impl_->frameSemaphore = dispatch_semaphore_create(kMaxFramesInFlight);
}

MetalContext::~MetalContext() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

bool MetalContext::initWithLayer(CAMetalLayer* layer, int width, int height) {
    if (!layer) return false;
    impl_->layer = layer;

    if (!impl_->device) {
        impl_->device = MTLCreateSystemDefaultDevice();
        if (!impl_->device) {
            NSLog(@"[AxolotlFlow] Metal is unavailable on this device");
            return false;
        }
    }

    layer.device = impl_->device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;

    if (!impl_->commandQueue) {
        impl_->commandQueue = [impl_->device newCommandQueue];
        if (!impl_->commandQueue) return false;
    }

    if (!impl_->library) {
        NSError* err = nil;
        impl_->library = [impl_->device newLibraryWithSource:kAxolotlMslSource options:nil error:&err];
        if (!impl_->library) {
            NSLog(@"[AxolotlFlow] Failed to compile Metal shaders: %@", err);
            return false;
        }
    }

    if (!impl_->depthState3D) {
        MTLDepthStencilDescriptor* desc3D = [[MTLDepthStencilDescriptor alloc] init];
        desc3D.depthCompareFunction = MTLCompareFunctionLess;
        desc3D.depthWriteEnabled = YES;
        impl_->depthState3D = [impl_->device newDepthStencilStateWithDescriptor:desc3D];
        if (!impl_->depthState3D) return false;
    }

    if (!impl_->depthState2D) {
        MTLDepthStencilDescriptor* desc2D = [[MTLDepthStencilDescriptor alloc] init];
        desc2D.depthCompareFunction = MTLCompareFunctionAlways;
        desc2D.depthWriteEnabled = NO;
        impl_->depthState2D = [impl_->device newDepthStencilStateWithDescriptor:desc2D];
        if (!impl_->depthState2D) return false;
    }

    resize(width, height);
    return true;
}

void MetalContext::resize(int width, int height) {
    impl_->drawableW = std::max(1, width);
    impl_->drawableH = std::max(1, height);
    CAMetalLayer* layer = impl_->layer;
    if (layer) {
        layer.drawableSize = CGSizeMake(impl_->drawableW, impl_->drawableH);
    }
}

bool MetalContext::beginFrame() {
    CAMetalLayer* layer = impl_->layer;
    if (!layer || !impl_->device || !impl_->commandQueue) return false;

    dispatch_semaphore_wait(impl_->frameSemaphore, DISPATCH_TIME_FOREVER);

    id<CAMetalDrawable> drawable = [layer nextDrawable];
    if (!drawable) {
        dispatch_semaphore_signal(impl_->frameSemaphore);
        return false;
    }

    id<MTLCommandBuffer> cmd = [impl_->commandQueue commandBuffer];
    if (!cmd) {
        dispatch_semaphore_signal(impl_->frameSemaphore);
        return false;
    }

    impl_->currentDrawable = drawable;
    impl_->currentCommandBuffer = cmd;
    impl_->currentEncoder = nil;
    impl_->frameSlot = (impl_->frameSlot + 1) % kMaxFramesInFlight;
    impl_->drawableW = std::max(1, static_cast<int>(drawable.texture.width));
    impl_->drawableH = std::max(1, static_cast<int>(drawable.texture.height));
    return true;
}

id<MTLRenderCommandEncoder> MetalContext::beginRenderPass(float r, float g, float b, float a) {
    if (impl_->currentEncoder) {
        return impl_->currentEncoder;
    }
    if (!impl_->currentCommandBuffer || !impl_->currentDrawable || !impl_->device) {
        return nil;
    }

    int w = static_cast<int>(impl_->currentDrawable.texture.width);
    int h = static_cast<int>(impl_->currentDrawable.texture.height);
    if (w <= 0 || h <= 0) return nil;

    if (!impl_->depthTexture || impl_->depthW != w || impl_->depthH != h) {
        MTLTextureDescriptor* depthDesc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                               width:static_cast<NSUInteger>(w)
                                                              height:static_cast<NSUInteger>(h)
                                                           mipmapped:NO];
        depthDesc.usage = MTLTextureUsageRenderTarget;
        depthDesc.storageMode = MTLStorageModePrivate;
        impl_->depthTexture = [impl_->device newTextureWithDescriptor:depthDesc];
        impl_->depthW = w;
        impl_->depthH = h;
    }

    MTLRenderPassDescriptor* rpd = [MTLRenderPassDescriptor renderPassDescriptor];
    rpd.colorAttachments[0].texture = impl_->currentDrawable.texture;
    rpd.colorAttachments[0].loadAction = MTLLoadActionClear;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
    rpd.colorAttachments[0].clearColor = MTLClearColorMake(r, g, b, a);

    rpd.depthAttachment.texture = impl_->depthTexture;
    rpd.depthAttachment.loadAction = MTLLoadActionClear;
    rpd.depthAttachment.storeAction = MTLStoreActionDontCare;
    rpd.depthAttachment.clearDepth = 1.0;

    id<MTLRenderCommandEncoder> enc = [impl_->currentCommandBuffer renderCommandEncoderWithDescriptor:rpd];
    if (!enc) return nil;

    MTLViewport vp{0.0, 0.0, static_cast<double>(w), static_cast<double>(h), 0.0, 1.0};
    [enc setViewport:vp];
    impl_->currentEncoder = enc;
    return enc;
}

void MetalContext::endFrame() {
    if (!impl_->currentCommandBuffer) return;

    if (impl_->currentEncoder) {
        [impl_->currentEncoder endEncoding];
        impl_->currentEncoder = nil;
    }

    dispatch_semaphore_t sem = impl_->frameSemaphore;
    [impl_->currentCommandBuffer addCompletedHandler:^(id<MTLCommandBuffer>) {
        dispatch_semaphore_signal(sem);
    }];

    if (impl_->currentDrawable) {
        [impl_->currentCommandBuffer presentDrawable:impl_->currentDrawable];
    }
    [impl_->currentCommandBuffer commit];

    impl_->currentCommandBuffer = nil;
    impl_->currentDrawable = nil;
}

void MetalContext::waitIdle() {
    if (!impl_->commandQueue) return;
    id<MTLCommandBuffer> barrier = [impl_->commandQueue commandBuffer];
    if (barrier) {
        [barrier commit];
        [barrier waitUntilCompleted];
    }
}

void MetalContext::shutdown() {
    waitIdle();
    impl_->currentEncoder = nil;
    impl_->currentCommandBuffer = nil;
    impl_->currentDrawable = nil;
    impl_->depthTexture = nil;
    impl_->depthState3D = nil;
    impl_->depthState2D = nil;
    impl_->library = nil;
    impl_->commandQueue = nil;
    impl_->device = nil;
    impl_->layer = nil;
    impl_->depthW = 0;
    impl_->depthH = 0;
}

id<MTLDevice> MetalContext::device() const { return impl_->device; }
id<MTLLibrary> MetalContext::shaderLibrary() const { return impl_->library; }
id<MTLRenderCommandEncoder> MetalContext::currentEncoder() const { return impl_->currentEncoder; }
id<MTLDepthStencilState> MetalContext::depthState3D() const { return impl_->depthState3D; }
id<MTLDepthStencilState> MetalContext::depthState2D() const { return impl_->depthState2D; }
int MetalContext::frameSlot() const { return impl_->frameSlot; }
int MetalContext::drawableWidth() const { return impl_->drawableW; }
int MetalContext::drawableHeight() const { return impl_->drawableH; }

}  // namespace axolotl
