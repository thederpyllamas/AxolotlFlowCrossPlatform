#pragma once

#include "../math/Math3D.hpp"
#include <android/native_window.h>
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif
#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>

namespace axolotl {

struct VulkanBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
};

struct VulkanTexture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSet descSet = VK_NULL_HANDLE;
    int width = 0;
    int height = 0;
};

class VulkanContext {
public:
    static constexpr int kMaxFramesInFlight = 2;
    static constexpr uint32_t kMax3DDrawsPerFrame = 512;

    static VulkanContext& shared();

    bool initDevice();
    bool setWindow(ANativeWindow* window, int width, int height);
    void onWindowResized(int width, int height);
    void destroySurface();
    void shutdown();
    void waitIdle();

    bool beginFrame();
    VkCommandBuffer beginRenderPass(float r, float g, float b, float a);
    void endFrame();

    bool hasActiveSwapchain() const;
    VkDevice device() const;
    VkCommandBuffer currentCommandBuffer() const;
    int frameIndex() const;
    uint32_t swapchainWidth() const;
    uint32_t swapchainHeight() const;
    uint32_t logicalWidth() const;
    uint32_t logicalHeight() const;
    const Mat4& clipFixMatrix() const;
    VkRect2D makeScissorRect(bool enabled, float glX, float glY, float glW, float glH,
                             int logicalW, int logicalH) const;

    VkPipeline pipelineLit3D() const;
    VkPipeline pipelineUnlit3D() const;
    VkPipeline pipelineUnlit3DBlend() const;
    VkPipeline pipelineSprite2D() const;
    VkPipelineLayout pipelineLayout3D() const;
    VkPipelineLayout pipelineLayout2D() const;
    VkDescriptorSet uboDescriptorSet(int frameIdx) const;
    uint32_t alloc3DUniformSlot(const void* data240Bytes);

    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                      VkMemoryPropertyFlags props, VulkanBuffer& out, bool mapMemory);
    void destroyBuffer(VulkanBuffer& buf);
    bool uploadStaticBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage, VulkanBuffer& out);

    bool createTextureRGBA8(const uint8_t* rgba, int width, int height, VulkanTexture& out);
    void destroyTexture(VulkanTexture& tex);

private:
    VulkanContext();
    ~VulkanContext();
    struct Impl;
    Impl* impl_ = nullptr;

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const;
    bool createSwapchainAndResources(int reqW, int reqH);
    void destroySwapchainResources();
    bool createPipelines();
    void destroyPipelines();
    VkShaderModule createShaderModule(const uint32_t* code, size_t sizeBytes) const;
    VkCommandBuffer beginOneTimeCommands();
    void endOneTimeCommands(VkCommandBuffer cmd);
};

}  // namespace axolotl
