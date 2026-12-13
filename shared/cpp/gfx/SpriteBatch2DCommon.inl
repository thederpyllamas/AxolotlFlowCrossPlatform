// Shared CPU-side SpriteBatch2D quad, 9-patch, and font layout methods included by GLES, Metal, and Vulkan backends.

namespace axolotl {

uint32_t SpriteBatch2D::packColor(const Color4& c) {
    uint32_t ri = static_cast<uint32_t>(clampf(c.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = static_cast<uint32_t>(clampf(c.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = static_cast<uint32_t>(clampf(c.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t ai = static_cast<uint32_t>(clampf(c.a, 0.0f, 1.0f) * 255.0f + 0.5f);
    return (ai << 24) | (bi << 16) | (gi << 8) | ri;
}

void SpriteBatch2D::drawRegion(UiRegionId id, float x, float y, float w, float h, const Color4& color) {
    if (id < 0 || id >= UI_REGION_COUNT || w <= 0.0f || h <= 0.0f) return;
    const UiRegionDef& reg = getUiRegions()[id];
    pushQuadTo(uiVerts_, x, y, x + w, y + h, reg.u0, reg.v0, reg.u1, reg.v1, packColor(color), kUiTexTarget);
}

void SpriteBatch2D::drawIcon(UiRegionId id, float cx, float cy, float size, const Color4& color) {
    drawRegion(id, cx - size * 0.5f, cy - size * 0.5f, size, size, color);
}

void SpriteBatch2D::drawSolidRect(float x, float y, float w, float h, const Color4& color) {
    drawRegion(UI_WHITE_PIXEL, x, y, w, h, color);
}

void SpriteBatch2D::drawRotatedWhite(float x, float y, float originX, float originY,
                                     float w, float h, float angleRad, const Color4& color) {
    if (uiVerts_.size() / 4 >= static_cast<size_t>(kMaxQuads)) {
        flushVerts(uiVerts_, kUiTexTarget);
    }
    const UiRegionDef& reg = getUiRegions()[UI_WHITE_PIXEL];
    uint32_t abgr = packColor(color);

    float c = std::cos(angleRad);
    float s = std::sin(angleRad);
    auto emit = [&](float lx, float ly, float u, float v) {
        float dx = lx - originX;
        float dy = ly - originY;
        float rx = x + originX + dx * c - dy * s;
        float ry = y + originY + dx * s + dy * c;
        uiVerts_.push_back(Vert2D{rx, ry, u, v, abgr});
    };
    emit(0.0f, 0.0f, reg.u0, reg.v1);
    emit(w, 0.0f, reg.u1, reg.v1);
    emit(w, h, reg.u1, reg.v0);
    emit(0.0f, h, reg.u0, reg.v0);
}

void SpriteBatch2D::drawNinePatch(UiRegionId id, const RectF& r, float cornerScale, const Color4& color) {
    drawNinePatch(id, r.x, r.y, r.w, r.h, cornerScale, color);
}

void SpriteBatch2D::drawNinePatch(UiRegionId id, float x, float y, float w, float h,
                                  float cornerScale, const Color4& color) {
    if (id < 0 || id >= UI_REGION_COUNT || w <= 1.0f || h <= 1.0f) return;
    const UiRegionDef& reg = getUiRegions()[id];

    float minBorderW = std::max(1.0f, reg.padL + reg.padR);
    float minBorderH = std::max(1.0f, reg.padT + reg.padB);
    float s = std::max(0.12f, std::min(cornerScale, std::min((w * 0.92f) / minBorderW, (h * 0.92f) / minBorderH)));

    float lw = reg.padL * s;
    float rw = reg.padR * s;
    float th = reg.padT * s;
    float bh = reg.padB * s;

    float xs[4] = {x, x + lw, x + w - rw, x + w};
    float ys[4] = {y, y + bh, y + h - th, y + h};

    float du = reg.u1 - reg.u0;
    float dv = reg.v1 - reg.v0;
    float us[4] = {
        reg.u0,
        reg.u0 + du * (reg.padL / reg.w),
        reg.u1 - du * (reg.padR / reg.w),
        reg.u1
    };
    float vs[4] = {
        reg.v1,
        reg.v1 - dv * (reg.padB / reg.h),
        reg.v0 + dv * (reg.padT / reg.h),
        reg.v0
    };

    uint32_t abgr = packColor(color);
    for (int row = 0; row < 3; ++row) {
        if (ys[row + 1] <= ys[row] + 0.01f) continue;
        for (int col = 0; col < 3; ++col) {
            if (xs[col + 1] <= xs[col] + 0.01f) continue;
            if (uiVerts_.size() / 4 >= static_cast<size_t>(kMaxQuads)) {
                flushVerts(uiVerts_, kUiTexTarget);
            }
            uiVerts_.push_back(Vert2D{xs[col],     ys[row],     us[col],     vs[row],     abgr});
            uiVerts_.push_back(Vert2D{xs[col + 1], ys[row],     us[col + 1], vs[row],     abgr});
            uiVerts_.push_back(Vert2D{xs[col + 1], ys[row + 1], us[col + 1], vs[row + 1], abgr});
            uiVerts_.push_back(Vert2D{xs[col],     ys[row + 1], us[col],     vs[row + 1], abgr});
        }
    }
}

int SpriteBatch2D::glyphIndexForCodepoint(uint32_t cp) {
    if (cp >= 32 && cp <= 126) return static_cast<int>(cp - 32);
    if (cp == 0x2022) return 95;  // bullet
    return 0;  // space
}

void SpriteBatch2D::measureText(const char* text, float scale, float& outW, float& outH) const {
    if (!text) {
        outW = 0.0f;
        outH = 0.0f;
        return;
    }
    const FontGlyphDef* glyphs = getFontGlyphs();
    float s = scale * (16.0f / kFontBasePixelSize);
    float w = 0.0f;
    for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0; ++p) {
        uint8_t b = *p;
        int gi = 0;
        if (b >= 32 && b <= 126) {
            gi = static_cast<int>(b - 32);
        } else if (b == 0xE2 && p[1] == 0x80 && p[2] == 0xA2) {
            gi = 95;
            p += 2;
        }
        w += glyphs[gi].advance * s;
    }
    outW = w;
    outH = kFontBasePixelSize * s * 0.78f;
}

void SpriteBatch2D::drawText(const char* text, float x, float y, float scale, const Color4& color) {
    if (!text || text[0] == '\0') return;
    const FontGlyphDef* glyphs = getFontGlyphs();
    float s = scale * (16.0f / kFontBasePixelSize);
    float penX = x;
    float baselineY = y - kFontAscender * s * 0.85f;
    uint32_t abgr = packColor(color);

    for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0; ++p) {
        uint8_t b = *p;
        int gi = 0;
        if (b >= 32 && b <= 126) {
            gi = static_cast<int>(b - 32);
        } else if (b == 0xE2 && p[1] == 0x80 && p[2] == 0xA2) {
            gi = 95;
            p += 2;
        }
        const FontGlyphDef& g = glyphs[gi];
        if (g.w > 0.0f && g.h > 0.0f) {
            float gx0 = penX + g.bearingX * s;
            float gy1 = baselineY + g.bearingY * s;
            float gy0 = gy1 - g.h * s;
            float gx1 = gx0 + g.w * s;
            pushQuadTo(fontVerts_, gx0, gy0, gx1, gy1, g.u0, g.v0, g.u1, g.v1, abgr, kFontTexTarget);
        }
        penX += g.advance * s;
    }
}

void SpriteBatch2D::drawCenteredText(const RectF& r, const char* text, float scale, const Color4& color) {
    float tw = 0.0f, th = 0.0f;
    measureText(text, scale, tw, th);
    float x = r.x + (r.w - tw) * 0.5f;
    float y = r.y + (r.h + th) * 0.5f;
    drawText(text, x, y, scale, color);
}

}  // namespace axolotl
