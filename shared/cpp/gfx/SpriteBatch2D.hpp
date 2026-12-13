#pragma once

#include "FontAtlasData.hpp"
#if !defined(AXOLOTL_GFX_METAL) && !defined(AXOLOTL_GFX_VULKAN)
#include "GlHeaders.hpp"
#endif
#include "UiAtlasData.hpp"
#include "../math/Math3D.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace axolotl {

struct Color4 {
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    Color4() = default;
    Color4(float r_, float g_, float b_, float a_ = 1.0f) : r(r_), g(g_), b(b_), a(a_) {}
};

class SpriteBatch2D {
public:
    SpriteBatch2D();
    ~SpriteBatch2D();

    bool init(const uint8_t* uiPng, size_t uiLen, const uint8_t* fontPng, size_t fontLen);
    void shutdown();

    void begin(int screenW, int screenH);
    void flush();
    void end();

    void setScissor(bool enabled, float x = 0, float y = 0, float w = 0, float h = 0);

    void drawRegion(UiRegionId id, float x, float y, float w, float h, const Color4& color = Color4());
    void drawIcon(UiRegionId id, float cx, float cy, float size, const Color4& color = Color4());
    void drawRotatedWhite(float x, float y, float originX, float originY,
                          float w, float h, float angleRad, const Color4& color);
    void drawSolidRect(float x, float y, float w, float h, const Color4& color);
    void drawNinePatch(UiRegionId id, float x, float y, float w, float h,
                       float cornerScale, const Color4& color = Color4());
    void drawNinePatch(UiRegionId id, const RectF& r,
                       float cornerScale, const Color4& color = Color4());

    void measureText(const char* text, float scale, float& outW, float& outH) const;
    void measureText(const std::string& text, float scale, float& outW, float& outH) const {
        measureText(text.c_str(), scale, outW, outH);
    }
    void drawText(const char* text, float x, float y, float scale, const Color4& color);
    void drawText(const std::string& text, float x, float y, float scale, const Color4& color) {
        drawText(text.c_str(), x, y, scale, color);
    }
    void drawCenteredText(const RectF& r, const char* text, float scale, const Color4& color);
    void drawCenteredText(const RectF& r, const std::string& text, float scale, const Color4& color) {
        drawCenteredText(r, text.c_str(), scale, color);
    }

    int drawCallsThisFrame() const { return drawCalls_; }

private:
    static constexpr int kMaxQuads = 2048;
    static constexpr int kVboRingSize = 8;

    struct Vert2D {
        float x, y;
        float u, v;
        uint32_t abgr;
    };

    int screenW_ = 1;
    int screenH_ = 1;
    int drawCalls_ = 0;
    std::vector<Vert2D> uiVerts_;
    std::vector<Vert2D> fontVerts_;
    Mat4 proj_;

#if defined(AXOLOTL_GFX_METAL) || defined(AXOLOTL_GFX_VULKAN)
    struct BackendData;
    std::unique_ptr<BackendData> backend_;
    int activeTexKind_ = 0;  // 0=none, 1=ui, 2=font
    void flushVerts(std::vector<Vert2D>& verts, int texKind);
    void pushQuadTo(std::vector<Vert2D>& dst, float x0, float y0, float x1, float y1,
                    float u0, float v0, float u1, float v1, uint32_t abgr, int texKindForOverflow);
#else
    GLuint program_ = 0;
    GLint locProj_ = -1;
    GLint locTex_ = -1;
    GLint attrPos_ = -1;
    GLint attrUv_ = -1;
    GLint attrColor_ = -1;

    GLuint uiTex_ = 0;
    GLuint fontTex_ = 0;
    GLuint boundTex_ = 0;
    GLuint vboRing_[kVboRingSize]{};
    int vboCursor_ = 0;
    GLuint ibo_ = 0;

    GLuint uploadTexture(const uint8_t* pngData, size_t len);
    void flushVerts(std::vector<Vert2D>& verts, GLuint tex);
    void pushQuadTo(std::vector<Vert2D>& dst, float x0, float y0, float x1, float y1,
                    float u0, float v0, float u1, float v1, uint32_t abgr, GLuint texForOverflow);
#endif

    static uint32_t packColor(const Color4& c);
    static int glyphIndexForCodepoint(uint32_t cp);
};

}  // namespace axolotl
