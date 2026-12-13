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

SpriteBatch2D::SpriteBatch2D() = default;
SpriteBatch2D::~SpriteBatch2D() = default;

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

}  // namespace axolotl

#define kUiTexTarget uiTex_
#define kFontTexTarget fontTex_
#include "SpriteBatch2DCommon.inl"
#undef kUiTexTarget
#undef kFontTexTarget
