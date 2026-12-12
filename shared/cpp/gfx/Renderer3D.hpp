#pragma once

#include "AxolotlMeshBuilder.hpp"
#include "GlHeaders.hpp"
#include "../engine/GameSimulation.hpp"
#include "../math/Math3D.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace axolotl {

enum class GpuQuality : int {
    HIGH = 0,
    BALANCED = 1,
    FAST = 2
};

inline const char* gpuQualityShortTag(GpuQuality q) {
    switch (q) {
        case GpuQuality::HIGH: return "HI";
        case GpuQuality::BALANCED: return "MD";
        case GpuQuality::FAST: return "LO";
    }
    return "HI";
}

inline GpuQuality nextGpuQuality(GpuQuality q) {
    switch (q) {
        case GpuQuality::HIGH: return GpuQuality::BALANCED;
        case GpuQuality::BALANCED: return GpuQuality::FAST;
        case GpuQuality::FAST: return GpuQuality::HIGH;
    }
    return GpuQuality::HIGH;
}

class Renderer3D {
public:
    bool init(GpuQuality initialQuality);
    void shutdown();

    void setGpuQuality(GpuQuality quality);
    GpuQuality gpuQuality() const { return gpuQuality_; }

    void updateCameraFraming(int boardW, int boardD, int screenW, int screenH);
    void renderBackdropOnly(int screenW, int screenH);

    void syncVoxelMeshIfDirty(GameSimulation& sim);

    void render(
        float dt,
        const GameSimulation& sim,
        int screenW,
        int screenH,
        int selectedQueueCol,
        float selectionFlashTimer,
        bool handModeActive,
        bool superShooterActive
    );

    float queuePodAnimatedZ(float frontZ, int rowFromFront, float stepTimer, int startRow) const;
    Vec3 projectWorldToScreen(const Vec3& world, float screenW, float screenH) const;
    const OrthoCamera& camera() const { return camera_; }
    int drawCallsThisFrame() const { return drawCalls_; }

private:
    static constexpr int kMaxFxBoxes = 128;
    static constexpr int kVertsPerBox = 24;
    static constexpr int kIndicesPerBox = 36;
    static constexpr int kFloatsPerVert = 7;
    static constexpr int kFloatsPerBox = kVertsPerBox * kFloatsPerVert;
    static constexpr int kMaxMeshVerts = 65000;
    static constexpr int kMaxMeshIndices = 98000;

    struct GpuMesh {
        GLuint vbo = 0;
        GLuint ibo = 0;
        GLsizei indexCount = 0;
    };

    GpuQuality gpuQuality_ = GpuQuality::HIGH;
    OrthoCamera camera_;
    float elapsed_ = 0.0f;
    int drawCalls_ = 0;

    GLuint program_ = 0;
    GLint attrPos_ = -1;
    GLint attrNormal_ = -1;
    GLint attrColor_ = -1;
    GLint locMvp_ = -1;
    GLint locModel_ = -1;
    GLint locTint_ = -1;
    GLint locAccentTint_ = -1;
    GLint locAmbient_ = -1;
    GLint locLightDir0_ = -1;
    GLint locLightCol0_ = -1;
    GLint locLightDir1_ = -1;
    GLint locLightCol1_ = -1;
    GLint locUseLighting_ = -1;

    GpuMesh trayMesh_;
    GpuMesh holeMesh_;
    GpuMesh rockTunnelMesh_;
    GpuMesh axolotlFrontMesh_;
    GpuMesh axolotlRearMesh_;
    GpuMesh unitBoxMesh_;
    GpuMesh tongueMesh_;
    GpuMesh selectRingMesh_;
    GpuMesh rippleRingMesh_;
    GpuMesh shadowDiscMesh_;

    GpuMesh voxelMesh_;
    GpuMesh fxMesh_;

    std::vector<float> voxelVerts_;
    std::vector<int16_t> voxelIndices_;
    std::vector<float> fxVerts_;
    int fxBoxCount_ = 0;

    bool createStaticMesh(GpuMesh& out, const StaticMeshData& data);
    void destroyMesh(GpuMesh& m);
    void bindShaderCommon(bool isVoxelLight);
    void drawMesh(const GpuMesh& mesh, const Mat4& model,
                  float r, float g, float b, float a,
                  float ar, float ag, float ab, float aa,
                  bool useLighting = true);

    void drawAxolotl(
        const std::array<PaletteColor, kPaletteSize>& palette,
        float x, float y, float z,
        float yawRad, int colorId, float scale,
        float tailPhase, float chewPulse,
        bool showSelectRing, int freezeCount, int chainId,
        bool dimmed, float multOverride, bool drawShadowDisc
    );

    void emitFxBox(float cx, float cy, float cz,
                   float sx, float sy, float sz,
                   float yawDeg, float r, float g, float b);

    void getColorOrMystery(const std::array<PaletteColor, kPaletteSize>& palette,
                           int colorId, float mult, float& outR, float& outG, float& outB) const;
    void getGillAccent(const std::array<PaletteColor, kPaletteSize>& palette,
                       int colorId, float mult, float& outR, float& outG, float& outB) const;
};

}  // namespace axolotl
