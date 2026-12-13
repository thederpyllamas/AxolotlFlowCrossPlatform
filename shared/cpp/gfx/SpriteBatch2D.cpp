#include "SpriteBatch2D.hpp"
#include "GlShaders.hpp"
#include "PngLoader.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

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

    uiVerts_.reserve(kMaxQuads * 4);
    fontVerts_.reserve(kMaxQuads * 4);

    glGenBuffers(kVboRingSize, vboRing_);
    for (int i = 0; i < kVboRingSize; ++i) {
        glBindBuffer(GL_ARRAY_BUFFER, vboRing_[i]);
        glBufferData(GL_ARRAY_BUFFER, 4 * sizeof(Vert2D), nullptr, GL_STREAM_DRAW);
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
    if (vboRing_[0]) {
        glDeleteBuffers(kVboRingSize, vboRing_);
        std::memset(vboRing_, 0, sizeof(vboRing_));
    }
    if (ibo_) { glDeleteBuffers(1, &ibo_); ibo_ = 0; }
    if (program_) { glDeleteProgram(program_); program_ = 0; }
}

void SpriteBatch2D::begin(int screenW, int screenH) {
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);
    drawCalls_ = 0;
    boundTex_ = 0;
    uiVerts_.clear();
    fontVerts_.clear();
    proj_ = Mat4::ortho(0.0f, static_cast<float>(screenW_), 0.0f, static_cast<float>(screenH_), -1.0f, 1.0f);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (program_) {
        glUseProgram(program_);
        glUniformMatrix4fv(locProj_, 1, GL_FALSE, proj_.m);
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(locTex_, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        glEnableVertexAttribArray(attrPos_);
        glEnableVertexAttribArray(attrUv_);
        glEnableVertexAttribArray(attrColor_);
    }
}

void SpriteBatch2D::flushVerts(std::vector<Vert2D>& verts, GLuint tex) {
    if (verts.empty() || !program_) return;

    if (boundTex_ != tex) {
        boundTex_ = tex;
        glBindTexture(GL_TEXTURE_2D, tex);
    }

    GLuint vbo = vboRing_[vboCursor_];
    vboCursor_ = (vboCursor_ + 1) % kVboRingSize;

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vert2D), verts.data(), GL_STREAM_DRAW);

    glVertexAttribPointer(attrPos_, 2, GL_FLOAT, GL_FALSE, sizeof(Vert2D), reinterpret_cast<const void*>(0));
    glVertexAttribPointer(attrUv_, 2, GL_FLOAT, GL_FALSE, sizeof(Vert2D), reinterpret_cast<const void*>(8));
    glVertexAttribPointer(attrColor_, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vert2D), reinterpret_cast<const void*>(16));

    int quadCount = static_cast<int>(verts.size() / 4);
    glDrawElements(GL_TRIANGLES, quadCount * 6, GL_UNSIGNED_SHORT, nullptr);
    ++drawCalls_;

    verts.clear();
}

void SpriteBatch2D::flush() {
    flushVerts(uiVerts_, uiTex_);
    flushVerts(fontVerts_, fontTex_);
}

void SpriteBatch2D::end() {
    flush();
    if (program_) {
        glDisableVertexAttribArray(attrPos_);
        glDisableVertexAttribArray(attrUv_);
        glDisableVertexAttribArray(attrColor_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    }
    boundTex_ = 0;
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

void SpriteBatch2D::pushQuadTo(std::vector<Vert2D>& dst, float x0, float y0, float x1, float y1,
                               float u0, float v0, float u1, float v1, uint32_t abgr, GLuint texForOverflow) {
    if (dst.size() / 4 >= static_cast<size_t>(kMaxQuads)) {
        flushVerts(dst, texForOverflow);
    }
    dst.push_back(Vert2D{x0, y0, u0, v1, abgr});
    dst.push_back(Vert2D{x1, y0, u1, v1, abgr});
    dst.push_back(Vert2D{x1, y1, u1, v0, abgr});
    dst.push_back(Vert2D{x0, y1, u0, v0, abgr});
}

void SpriteBatch2D::drawRegion(UiRegionId id, float x, float y, float w, float h, const Color4& color) {
    if (id < 0 || id >= UI_REGION_COUNT || w <= 0.0f || h <= 0.0f) return;
    const UiRegionDef& reg = getUiRegions()[id];
    pushQuadTo(uiVerts_, x, y, x + w, y + h, reg.u0, reg.v0, reg.u1, reg.v1, packColor(color), uiTex_);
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
        flushVerts(uiVerts_, uiTex_);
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
                flushVerts(uiVerts_, uiTex_);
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
            pushQuadTo(fontVerts_, gx0, gy0, gx1, gy1, g.u0, g.v0, g.u1, g.v1, abgr, fontTex_);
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
