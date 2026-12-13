#pragma once

#ifdef __OBJC__
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#endif

namespace axolotl {

class MetalContext {
public:
    static constexpr int kMaxFramesInFlight = 3;

    static MetalContext& shared();

#ifdef __OBJC__
    bool initWithLayer(CAMetalLayer* layer, int width, int height);
    void resize(int width, int height);
    bool beginFrame();
    id<MTLRenderCommandEncoder> beginRenderPass(float r, float g, float b, float a);
    void endFrame();
    void waitIdle();
    void shutdown();

    id<MTLDevice> device() const;
    id<MTLLibrary> shaderLibrary() const;
    id<MTLRenderCommandEncoder> currentEncoder() const;
    id<MTLDepthStencilState> depthState3D() const;
    id<MTLDepthStencilState> depthState2D() const;
#endif

    int frameSlot() const;
    int drawableWidth() const;
    int drawableHeight() const;

private:
    MetalContext();
    ~MetalContext();
    struct Impl;
    Impl* impl_ = nullptr;
};

}  // namespace axolotl
