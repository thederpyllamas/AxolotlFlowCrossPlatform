#include "SpriteBatch2D.hpp"
#include "GlShaders.hpp"
#include "PngLoader.hpp"

#include <algorithm>
#include <cmath>

namespace axolotl {
namespace {

GLuint compileShader(GLenum type, const char* src) {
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

}  // namespace

uint32_t SpriteBatch2D::packColor(const Color4& c) {
    uint32_t ri = static_cast<uint32_t>(clampf(c.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = static_cast<uint32_t>(clampf(c.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = static_cast<uint32_t>(clampf(c.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t ai = static_cast<uint32_t>(clampf(c.a, 0.0f, 1.0f) * 255.0f + 0.5f);
    return (ai << 24) | (bi << 16) | (gi << 8) | ri;
}

GLuint SpriteBatch2D::uploadTexture(const uint8_t* pngData, size_t len) {
    PngImage img;
    if (!decodePngFromMemory(pngData, len, img)) return 0;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.width, img.height, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    return tex;
}

bool SpriteBatch2D::init(const uint8_t* uiPng, size_t uiLen, const uint8_t* fontPng, size_t fontLen) {
    GLuint vs = compileShader(GL_VERTEX_SHADER, getVert2DShader());
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, getFrag2DShader());
    if (!vs || !fs) return false;

    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
        glDeleteProgram(program_);
        program_ = 0;
        return false;
    }

    locProj_ = glGetUniformLocation(program_, "uProj");
    locTex_ = glGetUniformLocation(program_, "uTex");
    attrPos_ = glGetAttribLocation(program_, "aPos");
    attrUv_ = glGetAttribLocation(program_, "aUv");
    attrColor_ = glGetAttribLocation(program_, "aColor");

    uiTex_ = uploadTexture(uiPng, uiLen);
    fontTex_ = uploadTexture(fontPng, fontLen);
    if (!uiTex_ || !fontTex_) return false;

    verts_.reserve(kMaxQuads * 4);

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, kMaxQuads * 4 * sizeof(Vert2D), nullptr, GL_DYNAMIC_DRAW);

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
    glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(uint16_t), idx.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

void SpriteBatch2D::shutdown() {
    if (uiTex_) { glDeleteTextures(1, &uiTex_); uiTex_ = 0; }
    if (fontTex_) { glDeleteTextures(1, &fontTex_); fontTex_ = 0; }
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (ibo_) { glDeleteBuffers(1, &ibo_); ibo_ = 0; }
    if (program_) { glDeleteProgram(program_); program_ = 0; }
}

void SpriteBatch2D::begin(int screenW, int screenH) {
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);
    drawCalls_ = 0;
    verts_.clear();
    currentTex_ = uiTex_;
    proj_ = Mat4::ortho(0.0f, static_cast<float>(screenW_), 0.0f, static_cast<float>(screenH_), -1.0f, 1.0f);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SpriteBatch2D::flush() {
    if (verts_.empty() || !program_) return;

    int quadCount = static_cast<int>(verts_.size() / 4);
    glUseProgram(program_);
    glUniformMatrix4fv(locProj_, 1, GL_FALSE, proj_.m);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, currentTex_);
    glUniform1i(locTex_, 0);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, verts_.size() * sizeof(Vert2D), verts_.data());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);

    glEnableVertexAttribArray(attrPos_);
    glEnableVertexAttribArray(attrUv_);
    glEnableVertexAttribArray(attrColor_);
    glVertexAttribPointer(attrPos_, 2, GL_FLOAT, GL_FALSE, sizeof(Vert2D), reinterpret_cast<const void*>(0));
    glVertexAttribPointer(attrUv_, 2, GL_FLOAT, GL_FALSE, sizeof(Vert2D), reinterpret_cast<const void*>(8));
    glVertexAttribPointer(attrColor_, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vert2D), reinterpret_cast<const void*>(16));

    glDrawElements(GL_TRIANGLES, quadCount * 6, GL_UNSIGNED_SHORT, nullptr);
    ++drawCalls_;

    glDisableVertexAttribArray(attrPos_);
    glDisableVertexAttribArray(attrUv_);
    glDisableVertexAttribArray(attrColor_);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    verts_.clear();
}

void SpriteBatch2D::end() {
    flush();
    glDisable(GL_BLEND);
}

void SpriteBatch2D::setScissor(bool enabled, float x, float y, float w, float h) {
    flush();
    if (enabled) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(static_cast<GLint>(x), static_cast<GLint>(y),
                  std::max(1, static_cast<GLsizei>(w)), std::max(1, static_cast<GLsizei>(h)));
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
}

void SpriteBatch2D::ensureTexture(GLuint tex) {
    if (currentTex_ != tex) {
        flush();
        currentTex_ = tex;
    }
    if (verts_.size() / 4 >= static_cast<size_t>(kMaxQuads)) {
        flush();
    }
}

void SpriteBatch2D::pushQuad(float x0, float y0, float x1, float y1,
                             float u0, float v0, float u1, float v1, uint32_t abgr) {
    if (verts_.size() / 4 >= static_cast<size_t>(kMaxQuads)) {
        flush();
    }
    // Y-up screen coords: bottom of quad is y0 (maps to v1 in top-down PNG), top is y1 (maps to v0)
    verts_.push_back(Vert2D{x0, y0, u0, v1, abgr});
    verts_.push_back(Vert2D{x1, y0, u1, v1, abgr});
    verts_.push_back(Vert2D{x1, y1, u1, v0, abgr});
    verts_.push_back(Vert2D{x0, y1, u0, v0, abgr});
}

void SpriteBatch2D::drawRegion(UiRegionId id, float x, float y, float w, float h, const Color4& color) {
    if (id < 0 || id >= UI_REGION_COUNT || w <= 0.0f || h <= 0.0f) return;
    ensureTexture(uiTex_);
    const UiRegionDef& reg = getUiRegions()[id];
    pushQuad(x, y, x + w, y + h, reg.u0, reg.v0, reg.u1, reg.v1, packColor(color));
}

void SpriteBatch2D::drawIcon(UiRegionId id, float cx, float cy, float size, const Color4& color) {
    drawRegion(id, cx - size * 0.5f, cy - size * 0.5f, size, size, color);
}

void SpriteBatch2D::drawSolidRect(float x, float y, float w, float h, const Color4& color) {
    drawRegion(UI_WHITE_PIXEL, x, y, w, h, color);
}

void SpriteBatch2D::drawRotatedWhite(float x, float y, float originX, float originY,
                                     float w, float h, float angleRad, const Color4& color) {
    ensureTexture(uiTex_);
    if (verts_.size() / 4 >= static_cast<size_t>(kMaxQuads)) flush();
    const UiRegionDef& reg = getUiRegions()[UI_WHITE_PIXEL];
    uint32_t abgr = packColor(color);

    float c = std::cos(angleRad);
    float s = std::sin(angleRad);
    auto emit = [&](float lx, float ly, float u, float v) {
        float dx = lx - originX;
        float dy = ly - originY;
        float rx = x + originX + dx * c - dy * s;
        float ry = y + originY + dx * s + dy * c;
        verts_.push_back(Vert2D{rx, ry, u, v, abgr});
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
    ensureTexture(uiTex_);
    const UiRegionDef& reg = getUiRegions()[id];

    float minBorderW = std::max(1.0f, reg.padL + reg.padR);
    float minBorderH = std::max(1.0f, reg.padT + reg.padB);
    float s = std::max(0.12f, std::min(cornerScale, std::min((w * 0.92f) / minBorderW, (h * 0.92f) / minBorderH)));

    float lw = reg.padL * s;
    float rw = reg.padR * s;
    float th = reg.padT * s;
    float bh = reg.padB * s;

    float xs[4] = {x, x + lw, x + w - rw, x + w};
    // Bottom-up Y screen coordinates (y is bottom, y+h is top)
    float ys[4] = {y, y + bh, y + h - th, y + h};

    float du = reg.u1 - reg.u0;
    float dv = reg.v1 - reg.v0;
    float us[4] = {
        reg.u0,
        reg.u0 + du * (reg.padL / reg.w),
        reg.u1 - du * (reg.padR / reg.w),
        reg.u1
    };
    // Top-down PNG V coords mapped to bottom-up screen Y:
    // bottom edge (ys[0]..ys[1]) corresponds to bottom of PNG (v1 - padB -> v1)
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
            if (verts_.size() / 4 >= static_cast<size_t>(kMaxQuads)) flush();
            verts_.push_back(Vert2D{xs[col],     ys[row],     us[col],     vs[row],     abgr});
            verts_.push_back(Vert2D{xs[col + 1], ys[row],     us[col + 1], vs[row],     abgr});
            verts_.push_back(Vert2D{xs[col + 1], ys[row + 1], us[col + 1], vs[row + 1], abgr});
            verts_.push_back(Vert2D{xs[col],     ys[row + 1], us[col],     vs[row + 1], abgr});
        }
    }
}

int SpriteBatch2D::glyphIndexForCodepoint(uint32_t cp) {
    if (cp >= 32 && cp <= 126) return static_cast<int>(cp - 32);
    if (cp == 0x2022) return 95;  // bullet
    return 0;  // space
}

void SpriteBatch2D::measureText(const std::string& text, float scale, float& outW, float& outH) const {
    const FontGlyphDef* glyphs = getFontGlyphs();
    float s = scale * (16.0f / kFontBasePixelSize);
    float w = 0.0f;
    for (size_t i = 0; i < text.size(); ++i) {
        uint8_t b = static_cast<uint8_t>(text[i]);
        uint32_t cp = b;
        if (b == 0xE2 && i + 2 < text.size() &&
            static_cast<uint8_t>(text[i + 1]) == 0x80 &&
            static_cast<uint8_t>(text[i + 2]) == 0xA2) {
            cp = 0x2022;
            i += 2;
        }
        int gi = glyphIndexForCodepoint(cp);
        w += glyphs[gi].advance * s;
    }
    outW = w;
    outH = kFontBasePixelSize * s * 0.78f;
}

void SpriteBatch2D::drawText(const std::string& text, float x, float y, float scale, const Color4& color) {
    if (text.empty()) return;
    ensureTexture(fontTex_);
    const FontGlyphDef* glyphs = getFontGlyphs();
    float s = scale * (16.0f / kFontBasePixelSize);
    float penX = x;
    float baselineY = y - kFontAscender * s * 0.85f;
    uint32_t abgr = packColor(color);

    for (size_t i = 0; i < text.size(); ++i) {
        uint8_t b = static_cast<uint8_t>(text[i]);
        uint32_t cp = b;
        if (b == 0xE2 && i + 2 < text.size() &&
            static_cast<uint8_t>(text[i + 1]) == 0x80 &&
            static_cast<uint8_t>(text[i + 2]) == 0xA2) {
            cp = 0x2022;
            i += 2;
        }
        int gi = glyphIndexForCodepoint(cp);
        const FontGlyphDef& g = glyphs[gi];
        if (g.w > 0.0f && g.h > 0.0f) {
            float gx0 = penX + g.bearingX * s;
            float gy1 = baselineY + g.bearingY * s;
            float gy0 = gy1 - g.h * s;
            float gx1 = gx0 + g.w * s;
            pushQuad(gx0, gy0, gx1, gy1, g.u0, g.v0, g.u1, g.v1, abgr);
        }
        penX += g.advance * s;
    }
}

void SpriteBatch2D::drawCenteredText(const RectF& r, const std::string& text, float scale, const Color4& color) {
    float tw = 0.0f, th = 0.0f;
    measureText(text, scale, tw, th);
    float x = r.x + (r.w - tw) * 0.5f;
    float y = r.y + (r.h + th) * 0.5f;
    drawText(text, x, y, scale, color);
}

}  // namespace axolotl
