#include "VulkanContext.hpp"
#include "VulkanSpirvShaders.hpp"

#include <android/log.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#define VK_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "AxolotlVulkan", __VA_ARGS__)
#define VK_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "AxolotlVulkan", __VA_ARGS__)

namespace axolotl {
namespace {

inline VkDeviceSize alignUp(VkDeviceSize val, VkDeviceSize align) {
    if (align <= 1) return val;
    return (val + align - 1) & ~(align - 1);
}

Mat4 computeClipFixMatrix(VkSurfaceTransformFlagBitsKHR transform) {
    Mat4 r = Mat4::identity();
    // Transform openGL clip space (Y up, Z in [-1, 1]) -> Vulkan clip space (Y down, Z in [0, 1])
    // combined with Android surface preTransform XY rotation.
    switch (transform) {
        case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:
            r.m[0] = 0.0f;  r.m[1] = 1.0f;
            r.m[4] = 1.0f;  r.m[5] = 0.0f;
            break;
        case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR:
            r.m[0] = -1.0f; r.m[1] = 0.0f;
            r.m[4] = 0.0f;  r.m[5] = 1.0f;
            break;
        case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR:
            r.m[0] = 0.0f;  r.m[1] = -1.0f;
            r.m[4] = -1.0f; r.m[5] = 0.0f;
            break;
        default:
            r.m[0] = 1.0f;  r.m[1] = 0.0f;
            r.m[4] = 0.0f;  r.m[5] = -1.0f;
            break;
    }
    r.m[10] = 0.5f;
    r.m[14] = 0.5f;
    return r;
}

}  // namespace

struct VulkanContext::Impl {
    bool deviceReady = false;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily = 0;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};
    VkDeviceSize uboStride = 256;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSetLayout uboDescSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout texDescSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout3D = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout2D = VK_NULL_HANDLE;

    VulkanBuffer uboBuffer;
    VkDescriptorSet uboDescSets[kMaxFramesInFlight]{};
    uint32_t uboDrawCursor = 0;

    VkCommandBuffer cmdBuffers[kMaxFramesInFlight]{};
    VkSemaphore imageAvailableSems[kMaxFramesInFlight]{};
    VkSemaphore renderFinishedSems[kMaxFramesInFlight]{};
    VkFence inFlightFences[kMaxFramesInFlight]{};
    int frameIdx = 0;

    ANativeWindow* window = nullptr;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapchainFormat = VK_FORMAT_R8G8B8A8_UNORM;
    VkFormat depthFormat = VK_FORMAT_D16_UNORM;
    VkExtent2D swapchainExtent{1, 1};
    VkSurfaceTransformFlagBitsKHR preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    Mat4 clipFix = computeClipFixMatrix(VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR);
    uint32_t logicalW = 1;
    uint32_t logicalH = 1;

    std::vector<VkImage> swapchainImages;
    std::vector<VkImageView> swapchainImageViews;
    VkImage depthImage = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory = VK_NULL_HANDLE;
    VkImageView depthImageView = VK_NULL_HANDLE;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> framebuffers;

    VkPipeline pipelineLit3D = VK_NULL_HANDLE;
    VkPipeline pipelineUnlit3D = VK_NULL_HANDLE;
    VkPipeline pipelineUnlit3DBlend = VK_NULL_HANDLE;
    VkPipeline pipelineSprite2D = VK_NULL_HANDLE;
    VkFormat pipelineColorFormat = VK_FORMAT_UNDEFINED;
    VkFormat pipelineDepthFormat = VK_FORMAT_UNDEFINED;

    bool frameActive = false;
    bool passStarted = false;
    uint32_t acquiredImageIdx = 0;
    bool swapchainOutOfDate = false;
};

VulkanContext& VulkanContext::shared() {
    static VulkanContext instance;
    return instance;
}

VulkanContext::VulkanContext() : impl_(new Impl()) {}

VulkanContext::~VulkanContext() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

uint32_t VulkanContext::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const {
    for (uint32_t i = 0; i < impl_->memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (impl_->memProps.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool VulkanContext::initDevice() {
    if (impl_->deviceReady) return true;

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "AxolotlFlow";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "AxolotlCore";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    const char* instExts[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
    };

    VkInstanceCreateInfo instInfo{};
    instInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instInfo.pApplicationInfo = &appInfo;
    instInfo.enabledExtensionCount = 2;
    instInfo.ppEnabledExtensionNames = instExts;

    if (vkCreateInstance(&instInfo, nullptr, &impl_->instance) != VK_SUCCESS) {
        VK_LOGE("vkCreateInstance failed");
        return false;
    }

    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(impl_->instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        VK_LOGE("No Vulkan physical devices found");
        return false;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(impl_->instance, &gpuCount, gpus.data());

    VkPhysicalDevice chosen = VK_NULL_HANDLE;
    uint32_t chosenFamily = 0;
    for (VkPhysicalDevice pd : gpus) {
        uint32_t qfCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfCount, nullptr);
        std::vector<VkQueueFamilyProperties> qfs(qfCount);
        vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfCount, qfs.data());
        for (uint32_t i = 0; i < qfCount; ++i) {
            if (qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                VkPhysicalDeviceProperties props{};
                vkGetPhysicalDeviceProperties(pd, &props);
                if (chosen == VK_NULL_HANDLE || props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
                    props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                    chosen = pd;
                    chosenFamily = i;
                }
                break;
            }
        }
    }
    if (chosen == VK_NULL_HANDLE) {
        VK_LOGE("No graphics-capable Vulkan physical device found");
        return false;
    }

    impl_->physicalDevice = chosen;
    impl_->graphicsQueueFamily = chosenFamily;
    vkGetPhysicalDeviceMemoryProperties(chosen, &impl_->memProps);

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(chosen, &props);
    impl_->uboStride = alignUp(240, std::max<VkDeviceSize>(256, props.limits.minUniformBufferOffsetAlignment));

    float queuePriority = 1.0f;
    VkDeviceQueueCreateInfo qInfo{};
    qInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qInfo.queueFamilyIndex = impl_->graphicsQueueFamily;
    qInfo.queueCount = 1;
    qInfo.pQueuePriorities = &queuePriority;

    const char* devExts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo devInfo{};
    devInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    devInfo.queueCreateInfoCount = 1;
    devInfo.pQueueCreateInfos = &qInfo;
    devInfo.enabledExtensionCount = 1;
    devInfo.ppEnabledExtensionNames = devExts;

    if (vkCreateDevice(chosen, &devInfo, nullptr, &impl_->device) != VK_SUCCESS) {
        VK_LOGE("vkCreateDevice failed");
        return false;
    }
    vkGetDeviceQueue(impl_->device, impl_->graphicsQueueFamily, 0, &impl_->graphicsQueue);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = impl_->graphicsQueueFamily;
    if (vkCreateCommandPool(impl_->device, &poolInfo, nullptr, &impl_->commandPool) != VK_SUCCESS) {
        VK_LOGE("vkCreateCommandPool failed");
        return false;
    }

    VkCommandBufferAllocateInfo cbAlloc{};
    cbAlloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbAlloc.commandPool = impl_->commandPool;
    cbAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbAlloc.commandBufferCount = kMaxFramesInFlight;
    if (vkAllocateCommandBuffers(impl_->device, &cbAlloc, impl_->cmdBuffers) != VK_SUCCESS) {
        VK_LOGE("vkAllocateCommandBuffers failed");
        return false;
    }

    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (int i = 0; i < kMaxFramesInFlight; ++i) {
        if (vkCreateSemaphore(impl_->device, &semInfo, nullptr, &impl_->imageAvailableSems[i]) != VK_SUCCESS ||
            vkCreateSemaphore(impl_->device, &semInfo, nullptr, &impl_->renderFinishedSems[i]) != VK_SUCCESS ||
            vkCreateFence(impl_->device, &fenceInfo, nullptr, &impl_->inFlightFences[i]) != VK_SUCCESS) {
            VK_LOGE("Failed to create Vulkan sync primitives");
            return false;
        }
    }

    // Descriptor layouts
    VkDescriptorSetLayoutBinding uboBinding{};
    uboBinding.binding = 0;
    uboBinding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    uboBinding.descriptorCount = 1;
    uboBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

    VkDescriptorSetLayoutCreateInfo uboLayoutInfo{};
    uboLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    uboLayoutInfo.bindingCount = 1;
    uboLayoutInfo.pBindings = &uboBinding;
    if (vkCreateDescriptorSetLayout(impl_->device, &uboLayoutInfo, nullptr, &impl_->uboDescSetLayout) != VK_SUCCESS) {
        return false;
    }

    VkDescriptorSetLayoutBinding texBinding{};
    texBinding.binding = 0;
    texBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    texBinding.descriptorCount = 1;
    texBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo texLayoutInfo{};
    texLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    texLayoutInfo.bindingCount = 1;
    texLayoutInfo.pBindings = &texBinding;
    if (vkCreateDescriptorSetLayout(impl_->device, &texLayoutInfo, nullptr, &impl_->texDescSetLayout) != VK_SUCCESS) {
        return false;
    }

    VkPipelineLayoutCreateInfo pl3DInfo{};
    pl3DInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl3DInfo.setLayoutCount = 1;
    pl3DInfo.pSetLayouts = &impl_->uboDescSetLayout;
    if (vkCreatePipelineLayout(impl_->device, &pl3DInfo, nullptr, &impl_->pipelineLayout3D) != VK_SUCCESS) {
        return false;
    }

    VkPushConstantRange push2D{};
    push2D.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    push2D.offset = 0;
    push2D.size = 64;

    VkPipelineLayoutCreateInfo pl2DInfo{};
    pl2DInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl2DInfo.setLayoutCount = 1;
    pl2DInfo.pSetLayouts = &impl_->texDescSetLayout;
    pl2DInfo.pushConstantRangeCount = 1;
    pl2DInfo.pPushConstantRanges = &push2D;
    if (vkCreatePipelineLayout(impl_->device, &pl2DInfo, nullptr, &impl_->pipelineLayout2D) != VK_SUCCESS) {
        return false;
    }

    VkDescriptorPoolSize poolSizes[2] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kMaxFramesInFlight },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16 }
    };
    VkDescriptorPoolCreateInfo dpInfo{};
    dpInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    dpInfo.maxSets = kMaxFramesInFlight + 16;
    dpInfo.poolSizeCount = 2;
    dpInfo.pPoolSizes = poolSizes;
    if (vkCreateDescriptorPool(impl_->device, &dpInfo, nullptr, &impl_->descriptorPool) != VK_SUCCESS) {
        return false;
    }

    VkDeviceSize totalUboBytes = static_cast<VkDeviceSize>(kMaxFramesInFlight) * kMax3DDrawsPerFrame * impl_->uboStride;
    if (!createBuffer(totalUboBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      impl_->uboBuffer, true)) {
        return false;
    }

    VkDescriptorSetLayout uboLayouts[kMaxFramesInFlight] = {impl_->uboDescSetLayout, impl_->uboDescSetLayout};
    VkDescriptorSetAllocateInfo dsAlloc{};
    dsAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsAlloc.descriptorPool = impl_->descriptorPool;
    dsAlloc.descriptorSetCount = kMaxFramesInFlight;
    dsAlloc.pSetLayouts = uboLayouts;
    if (vkAllocateDescriptorSets(impl_->device, &dsAlloc, impl_->uboDescSets) != VK_SUCCESS) {
        return false;
    }

    for (int i = 0; i < kMaxFramesInFlight; ++i) {
        VkDescriptorBufferInfo bInfo{};
        bInfo.buffer = impl_->uboBuffer.buffer;
        bInfo.offset = static_cast<VkDeviceSize>(i) * kMax3DDrawsPerFrame * impl_->uboStride;
        bInfo.range = 240;

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = impl_->uboDescSets[i];
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        write.pBufferInfo = &bInfo;
        vkUpdateDescriptorSets(impl_->device, 1, &write, 0, nullptr);
    }

    impl_->deviceReady = true;
    VK_LOGI("Vulkan device initialized: %s (uboStride=%llu)",
            props.deviceName, static_cast<unsigned long long>(impl_->uboStride));
    return true;
}

bool VulkanContext::setWindow(ANativeWindow* window, int width, int height) {
    if (!initDevice()) return false;
    if (!window) return false;

    waitIdle();
    destroySwapchainResources();
    if (impl_->surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(impl_->instance, impl_->surface, nullptr);
        impl_->surface = VK_NULL_HANDLE;
    }

    impl_->window = window;
    impl_->logicalW = static_cast<uint32_t>(std::max(1, width));
    impl_->logicalH = static_cast<uint32_t>(std::max(1, height));

    VkAndroidSurfaceCreateInfoKHR surfInfo{};
    surfInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    surfInfo.window = window;
    auto pfnCreateAndroidSurfaceKHR = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
        vkGetInstanceProcAddr(impl_->instance, "vkCreateAndroidSurfaceKHR"));
    VkResult surfRes = VK_ERROR_INITIALIZATION_FAILED;
    if (pfnCreateAndroidSurfaceKHR) {
        surfRes = pfnCreateAndroidSurfaceKHR(impl_->instance, &surfInfo, nullptr, &impl_->surface);
    } else {
        surfRes = vkCreateAndroidSurfaceKHR(impl_->instance, &surfInfo, nullptr, &impl_->surface);
    }
    if (surfRes != VK_SUCCESS || impl_->surface == VK_NULL_HANDLE) {
        VK_LOGE("vkCreateAndroidSurfaceKHR failed: %d", static_cast<int>(surfRes));
        return false;
    }

    VkBool32 supported = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(impl_->physicalDevice, impl_->graphicsQueueFamily, impl_->surface, &supported);
    if (!supported) {
        VK_LOGE("Selected queue family does not support Android surface presentation");
        return false;
    }

    return createSwapchainAndResources(width, height);
}

void VulkanContext::onWindowResized(int width, int height) {
    impl_->logicalW = static_cast<uint32_t>(std::max(1, width));
    impl_->logicalH = static_cast<uint32_t>(std::max(1, height));
    if (impl_->surface != VK_NULL_HANDLE) {
        impl_->swapchainOutOfDate = true;
    }
}

void VulkanContext::destroySurface() {
    waitIdle();
    destroySwapchainResources();
    if (impl_->surface != VK_NULL_HANDLE && impl_->instance != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(impl_->instance, impl_->surface, nullptr);
        impl_->surface = VK_NULL_HANDLE;
    }
    impl_->window = nullptr;
}

bool VulkanContext::createSwapchainAndResources(int reqW, int reqH) {
    if (impl_->surface == VK_NULL_HANDLE) return false;

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(impl_->physicalDevice, impl_->surface, &caps);

    uint32_t fmtCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(impl_->physicalDevice, impl_->surface, &fmtCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(fmtCount);
    if (fmtCount > 0) {
        vkGetPhysicalDeviceSurfaceFormatsKHR(impl_->physicalDevice, impl_->surface, &fmtCount, formats.data());
    }

    VkSurfaceFormatKHR chosenFmt{VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    if (!formats.empty()) {
        chosenFmt = formats[0];
        for (const auto& f : formats) {
            if ((f.format == VK_FORMAT_R8G8B8A8_UNORM || f.format == VK_FORMAT_B8G8R8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosenFmt = f;
                break;
            }
        }
    }
    impl_->swapchainFormat = chosenFmt.format;

    VkSurfaceTransformFlagBitsKHR preXform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    if (caps.supportedTransforms & caps.currentTransform) {
        if (caps.currentTransform == VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ||
            caps.currentTransform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
            caps.currentTransform == VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR ||
            caps.currentTransform == VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR) {
            preXform = caps.currentTransform;
        }
    }
    impl_->preTransform = preXform;
    impl_->clipFix = computeClipFixMatrix(preXform);

    VkExtent2D extent{};
    if (caps.currentExtent.width != UINT32_MAX && caps.currentExtent.height != UINT32_MAX) {
        extent = caps.currentExtent;
    } else {
        uint32_t w = static_cast<uint32_t>(std::max(1, reqW));
        uint32_t h = static_cast<uint32_t>(std::max(1, reqH));
        if (preXform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
            preXform == VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR) {
            std::swap(w, h);
        }
        extent.width = clampVal(w, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = clampVal(h, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) return false;
    impl_->swapchainExtent = extent;

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
        imageCount = caps.maxImageCount;
    }

    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    VkCompositeAlphaFlagBitsKHR alphaCandidates[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR
    };
    for (auto ca : alphaCandidates) {
        if (caps.supportedCompositeAlpha & ca) {
            compositeAlpha = ca;
            break;
        }
    }

    VkSwapchainCreateInfoKHR scInfo{};
    scInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    scInfo.surface = impl_->surface;
    scInfo.minImageCount = imageCount;
    scInfo.imageFormat = chosenFmt.format;
    scInfo.imageColorSpace = chosenFmt.colorSpace;
    scInfo.imageExtent = extent;
    scInfo.imageArrayLayers = 1;
    scInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    scInfo.preTransform = preXform;
    scInfo.compositeAlpha = compositeAlpha;
    scInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    scInfo.clipped = VK_TRUE;

    if (vkCreateSwapchainKHR(impl_->device, &scInfo, nullptr, &impl_->swapchain) != VK_SUCCESS) {
        VK_LOGE("vkCreateSwapchainKHR failed");
        return false;
    }

    uint32_t actualImages = 0;
    vkGetSwapchainImagesKHR(impl_->device, impl_->swapchain, &actualImages, nullptr);
    impl_->swapchainImages.resize(actualImages);
    vkGetSwapchainImagesKHR(impl_->device, impl_->swapchain, &actualImages, impl_->swapchainImages.data());

    impl_->swapchainImageViews.resize(actualImages, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < actualImages; ++i) {
        VkImageViewCreateInfo vInfo{};
        vInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vInfo.image = impl_->swapchainImages[i];
        vInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vInfo.format = impl_->swapchainFormat;
        vInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vInfo.subresourceRange.levelCount = 1;
        vInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(impl_->device, &vInfo, nullptr, &impl_->swapchainImageViews[i]) != VK_SUCCESS) {
            return false;
        }
    }

    // Choose depth format
    VkFormat depthCandidates[] = {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D24_UNORM_S8_UINT,
        VK_FORMAT_D16_UNORM
    };
    impl_->depthFormat = VK_FORMAT_D16_UNORM;
    for (VkFormat df : depthCandidates) {
        VkFormatProperties fProps{};
        vkGetPhysicalDeviceFormatProperties(impl_->physicalDevice, df, &fProps);
        if (fProps.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
            impl_->depthFormat = df;
            break;
        }
    }

    VkImageCreateInfo dImgInfo{};
    dImgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    dImgInfo.imageType = VK_IMAGE_TYPE_2D;
    dImgInfo.format = impl_->depthFormat;
    dImgInfo.extent = {extent.width, extent.height, 1};
    dImgInfo.mipLevels = 1;
    dImgInfo.arrayLayers = 1;
    dImgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    dImgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    dImgInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    dImgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(impl_->device, &dImgInfo, nullptr, &impl_->depthImage) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(impl_->device, impl_->depthImage, &memReq);
    uint32_t memType = findMemoryType(memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memType == UINT32_MAX) return false;

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = memType;
    if (vkAllocateMemory(impl_->device, &allocInfo, nullptr, &impl_->depthMemory) != VK_SUCCESS) {
        return false;
    }
    vkBindImageMemory(impl_->device, impl_->depthImage, impl_->depthMemory, 0);

    VkImageViewCreateInfo dViewInfo{};
    dViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    dViewInfo.image = impl_->depthImage;
    dViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    dViewInfo.format = impl_->depthFormat;
    dViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    dViewInfo.subresourceRange.levelCount = 1;
    dViewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(impl_->device, &dViewInfo, nullptr, &impl_->depthImageView) != VK_SUCCESS) {
        return false;
    }

    if (impl_->renderPass == VK_NULL_HANDLE ||
        impl_->pipelineColorFormat != impl_->swapchainFormat ||
        impl_->pipelineDepthFormat != impl_->depthFormat) {
        destroyPipelines();
        if (impl_->renderPass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(impl_->device, impl_->renderPass, nullptr);
            impl_->renderPass = VK_NULL_HANDLE;
        }

        VkAttachmentDescription attachments[2]{};
        attachments[0].format = impl_->swapchainFormat;
        attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        attachments[1].format = impl_->depthFormat;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
        subpass.pDepthStencilAttachment = &depthRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 2;
        rpInfo.pAttachments = attachments;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;
        rpInfo.dependencyCount = 1;
        rpInfo.pDependencies = &dep;
        if (vkCreateRenderPass(impl_->device, &rpInfo, nullptr, &impl_->renderPass) != VK_SUCCESS) {
            return false;
        }
        if (!createPipelines()) {
            return false;
        }
        impl_->pipelineColorFormat = impl_->swapchainFormat;
        impl_->pipelineDepthFormat = impl_->depthFormat;
    }

    impl_->framebuffers.resize(actualImages, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < actualImages; ++i) {
        VkImageView fbAtt[2] = {impl_->swapchainImageViews[i], impl_->depthImageView};
        VkFramebufferCreateInfo fbInfo{};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = impl_->renderPass;
        fbInfo.attachmentCount = 2;
        fbInfo.pAttachments = fbAtt;
        fbInfo.width = extent.width;
        fbInfo.height = extent.height;
        fbInfo.layers = 1;
        if (vkCreateFramebuffer(impl_->device, &fbInfo, nullptr, &impl_->framebuffers[i]) != VK_SUCCESS) {
            return false;
        }
    }

    impl_->swapchainOutOfDate = false;
    return true;
}

void VulkanContext::destroySwapchainResources() {
    if (impl_->device == VK_NULL_HANDLE) return;
    for (auto fb : impl_->framebuffers) {
        if (fb != VK_NULL_HANDLE) vkDestroyFramebuffer(impl_->device, fb, nullptr);
    }
    impl_->framebuffers.clear();

    if (impl_->depthImageView != VK_NULL_HANDLE) {
        vkDestroyImageView(impl_->device, impl_->depthImageView, nullptr);
        impl_->depthImageView = VK_NULL_HANDLE;
    }
    if (impl_->depthImage != VK_NULL_HANDLE) {
        vkDestroyImage(impl_->device, impl_->depthImage, nullptr);
        impl_->depthImage = VK_NULL_HANDLE;
    }
    if (impl_->depthMemory != VK_NULL_HANDLE) {
        vkFreeMemory(impl_->device, impl_->depthMemory, nullptr);
        impl_->depthMemory = VK_NULL_HANDLE;
    }

    for (auto iv : impl_->swapchainImageViews) {
        if (iv != VK_NULL_HANDLE) vkDestroyImageView(impl_->device, iv, nullptr);
    }
    impl_->swapchainImageViews.clear();
    impl_->swapchainImages.clear();

    if (impl_->swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(impl_->device, impl_->swapchain, nullptr);
        impl_->swapchain = VK_NULL_HANDLE;
    }
}

VkShaderModule VulkanContext::createShaderModule(const uint32_t* code, size_t sizeBytes) const {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = sizeBytes;
    info.pCode = code;
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(impl_->device, &info, nullptr, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

bool VulkanContext::createPipelines() {
    VkShaderModule mLitVert = createShaderModule(kSpvLit3DVert, kSpvLit3DVertSize);
    VkShaderModule mUnlitVert = createShaderModule(kSpvUnlit3DVert, kSpvUnlit3DVertSize);
    VkShaderModule mColorFrag = createShaderModule(kSpvColor3DFrag, kSpvColor3DFragSize);
    VkShaderModule m2DVert = createShaderModule(kSpvSprite2DVert, kSpvSprite2DVertSize);
    VkShaderModule m2DFrag = createShaderModule(kSpvSprite2DFrag, kSpvSprite2DFragSize);
    if (!mLitVert || !mUnlitVert || !mColorFrag || !m2DVert || !m2DFrag) {
        if (mLitVert) vkDestroyShaderModule(impl_->device, mLitVert, nullptr);
        if (mUnlitVert) vkDestroyShaderModule(impl_->device, mUnlitVert, nullptr);
        if (mColorFrag) vkDestroyShaderModule(impl_->device, mColorFrag, nullptr);
        if (m2DVert) vkDestroyShaderModule(impl_->device, m2DVert, nullptr);
        if (m2DFrag) vkDestroyShaderModule(impl_->device, m2DFrag, nullptr);
        return false;
    }

    VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynInfo{};
    dynInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynInfo.dynamicStateCount = 2;
    dynInfo.pDynamicStates = dynStates;

    VkPipelineViewportStateCreateInfo vpState{};
    vpState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vpState.viewportCount = 1;
    vpState.scissorCount = 1;

    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    // 3D pipelines (lit & unlit)
    VkVertexInputBindingDescription bind3D{0, 28, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs3D[3] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 24}
    };
    VkPipelineVertexInputStateCreateInfo vi3D{};
    vi3D.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi3D.vertexBindingDescriptionCount = 1;
    vi3D.pVertexBindingDescriptions = &bind3D;
    vi3D.vertexAttributeDescriptionCount = 3;
    vi3D.pVertexAttributeDescriptions = attrs3D;

    VkPipelineRasterizationStateCreateInfo rast3D{};
    rast3D.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rast3D.polygonMode = VK_POLYGON_MODE_FILL;
    rast3D.cullMode = VK_CULL_MODE_BACK_BIT;
    rast3D.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rast3D.lineWidth = 1.0f;

    VkPipelineDepthStencilStateCreateInfo ds3D{};
    ds3D.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds3D.depthTestEnable = VK_TRUE;
    ds3D.depthWriteEnable = VK_TRUE;
    ds3D.depthCompareOp = VK_COMPARE_OP_LESS;

    VkPipelineColorBlendAttachmentState cbOpaque{};
    cbOpaque.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                              VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    cbOpaque.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo cbState3D{};
    cbState3D.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cbState3D.attachmentCount = 1;
    cbState3D.pAttachments = &cbOpaque;

    VkPipelineShaderStageCreateInfo stages3D[2]{};
    stages3D[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages3D[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages3D[0].module = mLitVert;
    stages3D[0].pName = "main";
    stages3D[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages3D[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages3D[1].module = mColorFrag;
    stages3D[1].pName = "main";

    VkGraphicsPipelineCreateInfo gp3D{};
    gp3D.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp3D.stageCount = 2;
    gp3D.pStages = stages3D;
    gp3D.pVertexInputState = &vi3D;
    gp3D.pInputAssemblyState = &ia;
    gp3D.pViewportState = &vpState;
    gp3D.pRasterizationState = &rast3D;
    gp3D.pMultisampleState = &ms;
    gp3D.pDepthStencilState = &ds3D;
    gp3D.pColorBlendState = &cbState3D;
    gp3D.pDynamicState = &dynInfo;
    gp3D.layout = impl_->pipelineLayout3D;
    gp3D.renderPass = impl_->renderPass;

    bool ok = (vkCreateGraphicsPipelines(impl_->device, VK_NULL_HANDLE, 1, &gp3D, nullptr, &impl_->pipelineLit3D) == VK_SUCCESS);
    stages3D[0].module = mUnlitVert;
    ok = ok && (vkCreateGraphicsPipelines(impl_->device, VK_NULL_HANDLE, 1, &gp3D, nullptr, &impl_->pipelineUnlit3D) == VK_SUCCESS);

    VkPipelineColorBlendAttachmentState cbAlpha3D{};
    cbAlpha3D.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    cbAlpha3D.blendEnable = VK_TRUE;
    cbAlpha3D.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cbAlpha3D.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cbAlpha3D.colorBlendOp = VK_BLEND_OP_ADD;
    cbAlpha3D.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cbAlpha3D.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cbAlpha3D.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo cbState3DBlend{};
    cbState3DBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cbState3DBlend.attachmentCount = 1;
    cbState3DBlend.pAttachments = &cbAlpha3D;
    gp3D.pColorBlendState = &cbState3DBlend;
    ok = ok && (vkCreateGraphicsPipelines(impl_->device, VK_NULL_HANDLE, 1, &gp3D, nullptr, &impl_->pipelineUnlit3DBlend) == VK_SUCCESS);

    // 2D sprite pipeline
    VkVertexInputBindingDescription bind2D{0, 20, VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs2D[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, 8},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16}
    };
    VkPipelineVertexInputStateCreateInfo vi2D{};
    vi2D.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi2D.vertexBindingDescriptionCount = 1;
    vi2D.pVertexBindingDescriptions = &bind2D;
    vi2D.vertexAttributeDescriptionCount = 3;
    vi2D.pVertexAttributeDescriptions = attrs2D;

    VkPipelineRasterizationStateCreateInfo rast2D{};
    rast2D.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rast2D.polygonMode = VK_POLYGON_MODE_FILL;
    rast2D.cullMode = VK_CULL_MODE_NONE;
    rast2D.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rast2D.lineWidth = 1.0f;

    VkPipelineDepthStencilStateCreateInfo ds2D{};
    ds2D.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds2D.depthTestEnable = VK_FALSE;
    ds2D.depthWriteEnable = VK_FALSE;
    ds2D.depthCompareOp = VK_COMPARE_OP_ALWAYS;

    VkPipelineColorBlendAttachmentState cbAlpha{};
    cbAlpha.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                             VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    cbAlpha.blendEnable = VK_TRUE;
    cbAlpha.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cbAlpha.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cbAlpha.colorBlendOp = VK_BLEND_OP_ADD;
    cbAlpha.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cbAlpha.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cbAlpha.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo cbState2D{};
    cbState2D.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cbState2D.attachmentCount = 1;
    cbState2D.pAttachments = &cbAlpha;

    VkPipelineShaderStageCreateInfo stages2D[2]{};
    stages2D[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages2D[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages2D[0].module = m2DVert;
    stages2D[0].pName = "main";
    stages2D[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages2D[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages2D[1].module = m2DFrag;
    stages2D[1].pName = "main";

    VkGraphicsPipelineCreateInfo gp2D{};
    gp2D.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp2D.stageCount = 2;
    gp2D.pStages = stages2D;
    gp2D.pVertexInputState = &vi2D;
    gp2D.pInputAssemblyState = &ia;
    gp2D.pViewportState = &vpState;
    gp2D.pRasterizationState = &rast2D;
    gp2D.pMultisampleState = &ms;
    gp2D.pDepthStencilState = &ds2D;
    gp2D.pColorBlendState = &cbState2D;
    gp2D.pDynamicState = &dynInfo;
    gp2D.layout = impl_->pipelineLayout2D;
    gp2D.renderPass = impl_->renderPass;

    ok = ok && (vkCreateGraphicsPipelines(impl_->device, VK_NULL_HANDLE, 1, &gp2D, nullptr, &impl_->pipelineSprite2D) == VK_SUCCESS);

    vkDestroyShaderModule(impl_->device, mLitVert, nullptr);
    vkDestroyShaderModule(impl_->device, mUnlitVert, nullptr);
    vkDestroyShaderModule(impl_->device, mColorFrag, nullptr);
    vkDestroyShaderModule(impl_->device, m2DVert, nullptr);
    vkDestroyShaderModule(impl_->device, m2DFrag, nullptr);
    return ok;
}

void VulkanContext::destroyPipelines() {
    if (impl_->device == VK_NULL_HANDLE) return;
    if (impl_->pipelineLit3D != VK_NULL_HANDLE) { vkDestroyPipeline(impl_->device, impl_->pipelineLit3D, nullptr); impl_->pipelineLit3D = VK_NULL_HANDLE; }
    if (impl_->pipelineUnlit3D != VK_NULL_HANDLE) { vkDestroyPipeline(impl_->device, impl_->pipelineUnlit3D, nullptr); impl_->pipelineUnlit3D = VK_NULL_HANDLE; }
    if (impl_->pipelineUnlit3DBlend != VK_NULL_HANDLE) { vkDestroyPipeline(impl_->device, impl_->pipelineUnlit3DBlend, nullptr); impl_->pipelineUnlit3DBlend = VK_NULL_HANDLE; }
    if (impl_->pipelineSprite2D != VK_NULL_HANDLE) { vkDestroyPipeline(impl_->device, impl_->pipelineSprite2D, nullptr); impl_->pipelineSprite2D = VK_NULL_HANDLE; }
}

bool VulkanContext::beginFrame() {
    if (!impl_->deviceReady || impl_->surface == VK_NULL_HANDLE) return false;
    if (impl_->swapchain == VK_NULL_HANDLE || impl_->swapchainOutOfDate) {
        waitIdle();
        destroySwapchainResources();
        if (!createSwapchainAndResources(static_cast<int>(impl_->logicalW), static_cast<int>(impl_->logicalH))) {
            return false;
        }
    }

    int fi = impl_->frameIdx;
    vkWaitForFences(impl_->device, 1, &impl_->inFlightFences[fi], VK_TRUE, UINT64_MAX);

    VkResult res = vkAcquireNextImageKHR(impl_->device, impl_->swapchain, UINT64_MAX,
                                         impl_->imageAvailableSems[fi], VK_NULL_HANDLE,
                                         &impl_->acquiredImageIdx);
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        impl_->swapchainOutOfDate = true;
        return false;
    }
    if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) {
        return false;
    }
    if (res == VK_SUBOPTIMAL_KHR) {
        impl_->swapchainOutOfDate = true;
    }

    vkResetFences(impl_->device, 1, &impl_->inFlightFences[fi]);
    VkCommandBuffer cmd = impl_->cmdBuffers[fi];
    vkResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo bInfo{};
    bInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &bInfo) != VK_SUCCESS) {
        return false;
    }

    impl_->uboDrawCursor = 0;
    impl_->frameActive = true;
    impl_->passStarted = false;
    return true;
}

VkCommandBuffer VulkanContext::beginRenderPass(float r, float g, float b, float a) {
    if (!impl_->frameActive) return VK_NULL_HANDLE;
    VkCommandBuffer cmd = impl_->cmdBuffers[impl_->frameIdx];
    if (impl_->passStarted) return cmd;

    VkClearValue clears[2]{};
    clears[0].color.float32[0] = r;
    clears[0].color.float32[1] = g;
    clears[0].color.float32[2] = b;
    clears[0].color.float32[3] = a;
    clears[1].depthStencil.depth = 1.0f;
    clears[1].depthStencil.stencil = 0;

    VkRenderPassBeginInfo rpBegin{};
    rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpBegin.renderPass = impl_->renderPass;
    rpBegin.framebuffer = impl_->framebuffers[impl_->acquiredImageIdx];
    rpBegin.renderArea.offset = {0, 0};
    rpBegin.renderArea.extent = impl_->swapchainExtent;
    rpBegin.clearValueCount = 2;
    rpBegin.pClearValues = clears;

    vkCmdBeginRenderPass(cmd, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport vp{};
    vp.x = 0.0f;
    vp.y = 0.0f;
    vp.width = static_cast<float>(impl_->swapchainExtent.width);
    vp.height = static_cast<float>(impl_->swapchainExtent.height);
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);

    VkRect2D fullScissor{{0, 0}, impl_->swapchainExtent};
    vkCmdSetScissor(cmd, 0, 1, &fullScissor);

    impl_->passStarted = true;
    return cmd;
}

void VulkanContext::endFrame() {
    if (!impl_->frameActive) return;
    int fi = impl_->frameIdx;
    VkCommandBuffer cmd = impl_->cmdBuffers[fi];

    if (impl_->passStarted) {
        vkCmdEndRenderPass(cmd);
        impl_->passStarted = false;
    }
    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &impl_->imageAvailableSems[fi];
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &impl_->renderFinishedSems[fi];

    vkQueueSubmit(impl_->graphicsQueue, 1, &submit, impl_->inFlightFences[fi]);

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &impl_->renderFinishedSems[fi];
    present.swapchainCount = 1;
    present.pSwapchains = &impl_->swapchain;
    present.pImageIndices = &impl_->acquiredImageIdx;

    VkResult pRes = vkQueuePresentKHR(impl_->graphicsQueue, &present);
    if (pRes == VK_ERROR_OUT_OF_DATE_KHR || pRes == VK_SUBOPTIMAL_KHR) {
        impl_->swapchainOutOfDate = true;
    }

    impl_->frameActive = false;
    impl_->frameIdx = (fi + 1) % kMaxFramesInFlight;
}

VkRect2D VulkanContext::makeScissorRect(bool enabled, float glX, float glY, float glW, float glH,
                                        int logicalW, int logicalH) const {
    uint32_t sw = std::max<uint32_t>(1u, impl_->swapchainExtent.width);
    uint32_t sh = std::max<uint32_t>(1u, impl_->swapchainExtent.height);
    if (!enabled) {
        return VkRect2D{{0, 0}, {sw, sh}};
    }

    float lw = std::max(1.0f, static_cast<float>(logicalW));
    float lh = std::max(1.0f, static_cast<float>(logicalH));

    // GL NDC [-1, 1] corners (Y up)
    float nx0 = (glX / lw) * 2.0f - 1.0f;
    float nx1 = ((glX + glW) / lw) * 2.0f - 1.0f;
    float ny0 = (glY / lh) * 2.0f - 1.0f;
    float ny1 = ((glY + glH) / lh) * 2.0f - 1.0f;

    Vec3 c0 = impl_->clipFix.transformPoint(Vec3(nx0, ny0, 0.0f));
    Vec3 c1 = impl_->clipFix.transformPoint(Vec3(nx1, ny1, 0.0f));

    float px0 = (std::min(c0.x, c1.x) * 0.5f + 0.5f) * static_cast<float>(sw);
    float px1 = (std::max(c0.x, c1.x) * 0.5f + 0.5f) * static_cast<float>(sw);
    float py0 = (std::min(c0.y, c1.y) * 0.5f + 0.5f) * static_cast<float>(sh);
    float py1 = (std::max(c0.y, c1.y) * 0.5f + 0.5f) * static_cast<float>(sh);

    int32_t ix0 = clampVal(static_cast<int32_t>(std::floor(px0)), 0, static_cast<int32_t>(sw - 1));
    int32_t iy0 = clampVal(static_cast<int32_t>(std::floor(py0)), 0, static_cast<int32_t>(sh - 1));
    int32_t ix1 = clampVal(static_cast<int32_t>(std::ceil(px1)), ix0 + 1, static_cast<int32_t>(sw));
    int32_t iy1 = clampVal(static_cast<int32_t>(std::ceil(py1)), iy0 + 1, static_cast<int32_t>(sh));

    return VkRect2D{
        {ix0, iy0},
        {static_cast<uint32_t>(ix1 - ix0), static_cast<uint32_t>(iy1 - iy0)}
    };
}

uint32_t VulkanContext::alloc3DUniformSlot(const void* data240Bytes) {
    uint32_t slot = std::min(impl_->uboDrawCursor, kMax3DDrawsPerFrame - 1u);
    if (impl_->uboDrawCursor < kMax3DDrawsPerFrame - 1u) {
        ++impl_->uboDrawCursor;
    }
    uint32_t dynamicOffset = static_cast<uint32_t>(slot * impl_->uboStride);
    VkDeviceSize frameBase = static_cast<VkDeviceSize>(impl_->frameIdx) * kMax3DDrawsPerFrame * impl_->uboStride;
    uint8_t* dst = static_cast<uint8_t*>(impl_->uboBuffer.mapped) + frameBase + dynamicOffset;
    std::memcpy(dst, data240Bytes, 240);
    return dynamicOffset;
}

bool VulkanContext::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                                 VkMemoryPropertyFlags props, VulkanBuffer& out, bool mapMemory) {
    out = VulkanBuffer{};
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = std::max<VkDeviceSize>(4, size);
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(impl_->device, &info, nullptr, &out.buffer) != VK_SUCCESS) {
        return false;
    }
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(impl_->device, out.buffer, &req);
    uint32_t memType = findMemoryType(req.memoryTypeBits, props);
    if (memType == UINT32_MAX) {
        vkDestroyBuffer(impl_->device, out.buffer, nullptr);
        out.buffer = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = memType;
    if (vkAllocateMemory(impl_->device, &alloc, nullptr, &out.memory) != VK_SUCCESS) {
        vkDestroyBuffer(impl_->device, out.buffer, nullptr);
        out.buffer = VK_NULL_HANDLE;
        return false;
    }
    vkBindBufferMemory(impl_->device, out.buffer, out.memory, 0);
    out.size = info.size;
    if (mapMemory) {
        vkMapMemory(impl_->device, out.memory, 0, info.size, 0, &out.mapped);
    }
    return true;
}

void VulkanContext::destroyBuffer(VulkanBuffer& buf) {
    if (impl_->device == VK_NULL_HANDLE) return;
    if (buf.mapped && buf.memory != VK_NULL_HANDLE) {
        vkUnmapMemory(impl_->device, buf.memory);
        buf.mapped = nullptr;
    }
    if (buf.buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(impl_->device, buf.buffer, nullptr);
        buf.buffer = VK_NULL_HANDLE;
    }
    if (buf.memory != VK_NULL_HANDLE) {
        vkFreeMemory(impl_->device, buf.memory, nullptr);
        buf.memory = VK_NULL_HANDLE;
    }
    buf.size = 0;
}

VkCommandBuffer VulkanContext::beginOneTimeCommands() {
    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandPool = impl_->commandPool;
    alloc.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(impl_->device, &alloc, &cmd);
    VkCommandBufferBeginInfo bInfo{};
    bInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bInfo);
    return cmd;
}

void VulkanContext::endOneTimeCommands(VkCommandBuffer cmd) {
    vkEndCommandBuffer(cmd);
    VkSubmitInfo sub{};
    sub.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &cmd;
    vkQueueSubmit(impl_->graphicsQueue, 1, &sub, VK_NULL_HANDLE);
    vkQueueWaitIdle(impl_->graphicsQueue);
    vkFreeCommandBuffers(impl_->device, impl_->commandPool, 1, &cmd);
}

bool VulkanContext::uploadStaticBuffer(const void* data, VkDeviceSize size,
                                       VkBufferUsageFlags usage, VulkanBuffer& out) {
    if (!data || size == 0) return false;
    VulkanBuffer staging;
    if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, true)) {
        return false;
    }
    std::memcpy(staging.mapped, data, static_cast<size_t>(size));

    if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage,
                      VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out, false)) {
        destroyBuffer(staging);
        return false;
    }

    VkCommandBuffer cmd = beginOneTimeCommands();
    VkBufferCopy region{0, 0, size};
    vkCmdCopyBuffer(cmd, staging.buffer, out.buffer, 1, &region);
    endOneTimeCommands(cmd);
    destroyBuffer(staging);
    return true;
}

bool VulkanContext::createTextureRGBA8(const uint8_t* rgba, int width, int height, VulkanTexture& out) {
    if (!rgba || width <= 0 || height <= 0) return false;
    out = VulkanTexture{};
    out.width = width;
    out.height = height;

    VkDeviceSize bytes = static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * 4u;
    VulkanBuffer staging;
    if (!createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, true)) {
        return false;
    }
    std::memcpy(staging.mapped, rgba, static_cast<size_t>(bytes));

    VkImageCreateInfo imgInfo{};
    imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType = VK_IMAGE_TYPE_2D;
    imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imgInfo.extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    imgInfo.mipLevels = 1;
    imgInfo.arrayLayers = 1;
    imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(impl_->device, &imgInfo, nullptr, &out.image) != VK_SUCCESS) {
        destroyBuffer(staging);
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(impl_->device, out.image, &req);
    uint32_t memType = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memType == UINT32_MAX) {
        destroyBuffer(staging);
        destroyTexture(out);
        return false;
    }
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = memType;
    if (vkAllocateMemory(impl_->device, &alloc, nullptr, &out.memory) != VK_SUCCESS) {
        destroyBuffer(staging);
        destroyTexture(out);
        return false;
    }
    vkBindImageMemory(impl_->device, out.image, out.memory, 0);

    VkCommandBuffer cmd = beginOneTimeCommands();

    VkImageMemoryBarrier toTransfer{};
    toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.image = out.image;
    toTransfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toTransfer.subresourceRange.levelCount = 1;
    toTransfer.subresourceRange.layerCount = 1;
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &toTransfer);

    VkBufferImageCopy copy{};
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1;
    copy.imageExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

    VkImageMemoryBarrier toShader{};
    toShader.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    toShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toShader.image = out.image;
    toShader.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toShader.subresourceRange.levelCount = 1;
    toShader.subresourceRange.layerCount = 1;
    toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &toShader);

    endOneTimeCommands(cmd);
    destroyBuffer(staging);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = out.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(impl_->device, &viewInfo, nullptr, &out.view) != VK_SUCCESS) {
        destroyTexture(out);
        return false;
    }

    VkSamplerCreateInfo sampInfo{};
    sampInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(impl_->device, &sampInfo, nullptr, &out.sampler) != VK_SUCCESS) {
        destroyTexture(out);
        return false;
    }

    VkDescriptorSetAllocateInfo dsAlloc{};
    dsAlloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsAlloc.descriptorPool = impl_->descriptorPool;
    dsAlloc.descriptorSetCount = 1;
    dsAlloc.pSetLayouts = &impl_->texDescSetLayout;
    if (vkAllocateDescriptorSets(impl_->device, &dsAlloc, &out.descSet) != VK_SUCCESS) {
        destroyTexture(out);
        return false;
    }

    VkDescriptorImageInfo imgDesc{};
    imgDesc.sampler = out.sampler;
    imgDesc.imageView = out.view;
    imgDesc.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = out.descSet;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &imgDesc;
    vkUpdateDescriptorSets(impl_->device, 1, &write, 0, nullptr);
    return true;
}

void VulkanContext::destroyTexture(VulkanTexture& tex) {
    if (impl_->device == VK_NULL_HANDLE) return;
    if (tex.descSet != VK_NULL_HANDLE && impl_->descriptorPool != VK_NULL_HANDLE) {
        vkFreeDescriptorSets(impl_->device, impl_->descriptorPool, 1, &tex.descSet);
        tex.descSet = VK_NULL_HANDLE;
    }
    if (tex.sampler != VK_NULL_HANDLE) {
        vkDestroySampler(impl_->device, tex.sampler, nullptr);
        tex.sampler = VK_NULL_HANDLE;
    }
    if (tex.view != VK_NULL_HANDLE) {
        vkDestroyImageView(impl_->device, tex.view, nullptr);
        tex.view = VK_NULL_HANDLE;
    }
    if (tex.image != VK_NULL_HANDLE) {
        vkDestroyImage(impl_->device, tex.image, nullptr);
        tex.image = VK_NULL_HANDLE;
    }
    if (tex.memory != VK_NULL_HANDLE) {
        vkFreeMemory(impl_->device, tex.memory, nullptr);
        tex.memory = VK_NULL_HANDLE;
    }
}

void VulkanContext::waitIdle() {
    if (impl_->device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(impl_->device);
    }
}

void VulkanContext::shutdown() {
    if (!impl_->deviceReady && impl_->instance == VK_NULL_HANDLE) return;
    waitIdle();
    destroySurface();
    destroyPipelines();
    if (impl_->renderPass != VK_NULL_HANDLE && impl_->device != VK_NULL_HANDLE) {
        vkDestroyRenderPass(impl_->device, impl_->renderPass, nullptr);
        impl_->renderPass = VK_NULL_HANDLE;
    }
    destroyBuffer(impl_->uboBuffer);
    if (impl_->device != VK_NULL_HANDLE) {
        if (impl_->descriptorPool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(impl_->device, impl_->descriptorPool, nullptr);
            impl_->descriptorPool = VK_NULL_HANDLE;
        }
        if (impl_->pipelineLayout3D != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(impl_->device, impl_->pipelineLayout3D, nullptr);
            impl_->pipelineLayout3D = VK_NULL_HANDLE;
        }
        if (impl_->pipelineLayout2D != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(impl_->device, impl_->pipelineLayout2D, nullptr);
            impl_->pipelineLayout2D = VK_NULL_HANDLE;
        }
        if (impl_->uboDescSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(impl_->device, impl_->uboDescSetLayout, nullptr);
            impl_->uboDescSetLayout = VK_NULL_HANDLE;
        }
        if (impl_->texDescSetLayout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(impl_->device, impl_->texDescSetLayout, nullptr);
            impl_->texDescSetLayout = VK_NULL_HANDLE;
        }
        for (int i = 0; i < kMaxFramesInFlight; ++i) {
            if (impl_->imageAvailableSems[i] != VK_NULL_HANDLE) {
                vkDestroySemaphore(impl_->device, impl_->imageAvailableSems[i], nullptr);
                impl_->imageAvailableSems[i] = VK_NULL_HANDLE;
            }
            if (impl_->renderFinishedSems[i] != VK_NULL_HANDLE) {
                vkDestroySemaphore(impl_->device, impl_->renderFinishedSems[i], nullptr);
                impl_->renderFinishedSems[i] = VK_NULL_HANDLE;
            }
            if (impl_->inFlightFences[i] != VK_NULL_HANDLE) {
                vkDestroyFence(impl_->device, impl_->inFlightFences[i], nullptr);
                impl_->inFlightFences[i] = VK_NULL_HANDLE;
            }
        }
        if (impl_->commandPool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(impl_->device, impl_->commandPool, nullptr);
            impl_->commandPool = VK_NULL_HANDLE;
        }
        vkDestroyDevice(impl_->device, nullptr);
        impl_->device = VK_NULL_HANDLE;
    }
    if (impl_->instance != VK_NULL_HANDLE) {
        vkDestroyInstance(impl_->instance, nullptr);
        impl_->instance = VK_NULL_HANDLE;
    }
    impl_->deviceReady = false;
}

bool VulkanContext::hasActiveSwapchain() const { return impl_->swapchain != VK_NULL_HANDLE; }
VkDevice VulkanContext::device() const { return impl_->device; }
VkCommandBuffer VulkanContext::currentCommandBuffer() const {
    return impl_->frameActive ? impl_->cmdBuffers[impl_->frameIdx] : VK_NULL_HANDLE;
}
int VulkanContext::frameIndex() const { return impl_->frameIdx; }
uint32_t VulkanContext::swapchainWidth() const { return impl_->swapchainExtent.width; }
uint32_t VulkanContext::swapchainHeight() const { return impl_->swapchainExtent.height; }
uint32_t VulkanContext::logicalWidth() const { return impl_->logicalW; }
uint32_t VulkanContext::logicalHeight() const { return impl_->logicalH; }
const Mat4& VulkanContext::clipFixMatrix() const { return impl_->clipFix; }
VkPipeline VulkanContext::pipelineLit3D() const { return impl_->pipelineLit3D; }
VkPipeline VulkanContext::pipelineUnlit3D() const { return impl_->pipelineUnlit3D; }
VkPipeline VulkanContext::pipelineUnlit3DBlend() const { return impl_->pipelineUnlit3DBlend; }
VkPipeline VulkanContext::pipelineSprite2D() const { return impl_->pipelineSprite2D; }
VkPipelineLayout VulkanContext::pipelineLayout3D() const { return impl_->pipelineLayout3D; }
VkPipelineLayout VulkanContext::pipelineLayout2D() const { return impl_->pipelineLayout2D; }
VkDescriptorSet VulkanContext::uboDescriptorSet(int frameIdx) const {
    return impl_->uboDescSets[frameIdx % kMaxFramesInFlight];
}

}  // namespace axolotl
