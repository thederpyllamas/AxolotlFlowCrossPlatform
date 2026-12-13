#include "SpriteBatch2D.hpp"
#include "PngLoader.hpp"
#include "VulkanContext.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr int kUiTexTarget = 1;
constexpr int kFontTexTarget = 2;
constexpr int kVulkanRingSize = 16;

bool uploadVkTexture(VulkanContext& ctx, const uint8_t* pngData, size_t len, VulkanTexture& out) {
    PngImage img;
    if (!decodePngFromMemory(pngData, len, img)) return false;
    return ctx.createTextureRGBA8(img.rgba.data(), img.width, img.height, out);
}

}  // namespace

struct SpriteBatch2D::BackendData {
    VulkanTexture uiTex;
    VulkanTexture fontTex;
    VulkanBuffer vboRing[kVulkanRingSize];
    VulkanBuffer ibo;
    int vboCursor = 0;
};

SpriteBatch2D::SpriteBatch2D() : backend_(new BackendData()) {}
SpriteBatch2D::~SpriteBatch2D() { shutdown(); }

bool SpriteBatch2D::init(const uint8_t* uiPng, size_t uiLen, const uint8_t* fontPng, size_t fontLen) {
    VulkanContext& ctx = VulkanContext::shared();
    if (!ctx.initDevice()) return false;

    if (!uploadVkTexture(ctx, uiPng, uiLen, backend_->uiTex) ||
        !uploadVkTexture(ctx, fontPng, fontLen, backend_->fontTex)) {
        return false;
    }

    uiVerts_.reserve(kMaxQuads * 4);
    fontVerts_.reserve(kMaxQuads * 4);

    VkDeviceSize bufBytes = static_cast<VkDeviceSize>(kMaxQuads) * 4u * sizeof(Vert2D);
    for (int i = 0; i < kVulkanRingSize; ++i) {
        if (!ctx.createBuffer(bufBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              backend_->vboRing[i], true)) {
            return false;
        }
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
    return ctx.uploadStaticBuffer(idx.data(), idx.size() * sizeof(uint16_t),
                                  VK_BUFFER_USAGE_INDEX_BUFFER_BIT, backend_->ibo);
}

void SpriteBatch2D::shutdown() {
    if (!backend_) return;
    VulkanContext& ctx = VulkanContext::shared();
    ctx.waitIdle();
    ctx.destroyTexture(backend_->uiTex);
    ctx.destroyTexture(backend_->fontTex);
    for (int i = 0; i < kVulkanRingSize; ++i) {
        ctx.destroyBuffer(backend_->vboRing[i]);
    }
    ctx.destroyBuffer(backend_->ibo);
}

void SpriteBatch2D::begin(int screenW, int screenH) {
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);
    drawCalls_ = 0;
    activeTexKind_ = 0;
    uiVerts_.clear();
    fontVerts_.clear();
    proj_ = Mat4::ortho(0.0f, static_cast<float>(screenW_), 0.0f, static_cast<float>(screenH_), -1.0f, 1.0f);

    VulkanContext& ctx = VulkanContext::shared();
    VkCommandBuffer cmd = ctx.currentCommandBuffer();
    VkPipeline p2d = ctx.pipelineSprite2D();
    if (cmd != VK_NULL_HANDLE && p2d != VK_NULL_HANDLE) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p2d);
        vkCmdBindIndexBuffer(cmd, backend_->ibo.buffer, 0, VK_INDEX_TYPE_UINT16);
        VkRect2D fullScissor = ctx.makeScissorRect(false, 0, 0, 0, 0, screenW_, screenH_);
        vkCmdSetScissor(cmd, 0, 1, &fullScissor);
    }
}

void SpriteBatch2D::flushVerts(std::vector<Vert2D>& verts, int texKind) {
    if (verts.empty()) return;

    VulkanContext& ctx = VulkanContext::shared();
    VkCommandBuffer cmd = ctx.currentCommandBuffer();
    VkPipeline p2d = ctx.pipelineSprite2D();
    if (cmd == VK_NULL_HANDLE || p2d == VK_NULL_HANDLE) {
        verts.clear();
        return;
    }

    const VulkanTexture& tex = (texKind == kFontTexTarget) ? backend_->fontTex : backend_->uiTex;
    if (tex.descSet == VK_NULL_HANDLE) {
        verts.clear();
        return;
    }

    int slot = backend_->vboCursor;
    backend_->vboCursor = (backend_->vboCursor + 1) % kVulkanRingSize;
    VulkanBuffer& vbo = backend_->vboRing[slot];

    size_t maxVerts = static_cast<size_t>(kMaxQuads) * 4u;
    size_t copyVerts = std::min(verts.size(), maxVerts);
    std::memcpy(vbo.mapped, verts.data(), copyVerts * sizeof(Vert2D));

    VkPipelineLayout layout = ctx.pipelineLayout2D();
    if (activeTexKind_ != texKind) {
        activeTexKind_ = texKind;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &tex.descSet, 0, nullptr);
    }

    Mat4 fixedProj = ctx.clipFixMatrix() * proj_;
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(fixedProj.m), fixedProj.m);

    VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vbo.buffer, &zero);

    uint32_t quadCount = static_cast<uint32_t>(copyVerts / 4u);
    if (quadCount > 0) {
        vkCmdDrawIndexed(cmd, quadCount * 6u, 1, 0, 0, 0);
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
    VulkanContext& ctx = VulkanContext::shared();
    VkCommandBuffer cmd = ctx.currentCommandBuffer();
    if (cmd == VK_NULL_HANDLE) return;
    VkRect2D rect = ctx.makeScissorRect(enabled, x, y, w, h, screenW_, screenH_);
    vkCmdSetScissor(cmd, 0, 1, &rect);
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
