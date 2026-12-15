#pragma once

#include "AxolotlMeshBuilder.hpp"
#if !defined(AXOLOTL_GFX_METAL) && !defined(AXOLOTL_GFX_VULKAN)
#include "GlHeaders.hpp"
#endif
#include "../engine/GameSimulation.hpp"
#include "../math/Math3D.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace axolotl {

class Renderer3D {
public:
    Renderer3D();
    ~Renderer3D();

    bool init();
    void shutdown();

    void updateCameraFraming(const GameSimulation& sim, int screenW, int screenH,
                             float displayDensity = 1.0f);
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
    float queuePodAlpha(int rowFromFront, float stepTimer, int startRow) const;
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

    OrthoCamera camera_;
    float elapsed_ = 0.0f;
    float desiredVoxelHalfXZ_ = 0.455f;
    int drawCalls_ = 0;

    std::vector<float> voxelVerts_;
    std::vector<int16_t> voxelIndices_;
    std::vector<float> fxVerts_;
    int fxBoxCount_ = 0;

#if defined(AXOLOTL_GFX_METAL) || defined(AXOLOTL_GFX_VULKAN)
    struct BackendData;
    std::unique_ptr<BackendData> backend_;
#else
    struct GpuMesh {
        GLuint vbo = 0;
        GLuint ibo = 0;
        GLsizei indexCount = 0;
    };

    GLuint programLit_ = 0;
    GLuint programUnlit_ = 0;
    int activeProgramKind_ = 0;  // 0=none, 1=lit, 2=unlit
    GLuint boundVbo_ = 0;
    GLuint boundIbo_ = 0;

    // Lit program locations (attribute indices fixed: 0=aPos, 1=aColor, 2=aNormal)
    GLint locMvp_ = -1;
    GLint locModel_ = -1;
    GLint locTint_ = -1;
    GLint locAccentTint_ = -1;
    GLint locAmbient_ = -1;
    GLint locLightDir0_ = -1;
    GLint locLightCol0_ = -1;
    GLint locLightDir1_ = -1;
    GLint locLightCol1_ = -1;

    // Unlit program locations (attribute indices fixed: 0=aPos, 1=aColor)
    GLint unlitLocMvp_ = -1;
    GLint unlitLocTint_ = -1;
    GLint unlitLocAccentTint_ = -1;

    GpuMesh trayMesh_;
    float cachedTrayW_ = -1.0f;
    float cachedTrayD_ = -1.0f;
    GpuMesh holeMesh_;
    GpuMesh lilyPadMesh_;
    GpuMesh axolotlMesh_;
    GpuMesh unitBoxMesh_;
    GpuMesh tongueMesh_;
    GpuMesh selectRingMesh_;

    GpuMesh voxelMesh_;
    GpuMesh fxMesh_;

    bool createStaticMesh(GpuMesh& out, const StaticMeshData& data);
    void destroyMesh(GpuMesh& m);
    void ensureTrayMesh(float bw, float bd);
    void useLitProgram();
    void useUnlitProgram();
    void bindShaderCommon(bool isVoxelLight);
    void bindMeshBuffers(const GpuMesh& mesh, bool withNormal);
    void drawMeshLit(const GpuMesh& mesh, const Mat4& model,
                     float r, float g, float b, float a,
                     float ar, float ag, float ab, float aa);
    void drawMeshUnlit(const GpuMesh& mesh, const Mat4& model,
                       float r, float g, float b, float a,
                       float ar, float ag, float ab, float aa);

    void drawAxolotlUnlit(
        const std::array<PaletteColor, kPaletteSize>& palette,
        float x, float y, float z,
        float yawRad, int colorId, float scale,
        float tailPhase, float chewPulse,
        bool dimmed, float multOverride, float alpha = 1.0f
    );
#endif

    void emitFxBox(float cx, float cy, float cz,
                   float sx, float sy, float sz,
                   float yawDeg, float r, float g, float b);

    void getColorOrMystery(const std::array<PaletteColor, kPaletteSize>& palette,
                           int colorId, float mult, float& outR, float& outG, float& outB) const;
    void getGillAccent(const std::array<PaletteColor, kPaletteSize>& palette,
                       int colorId, float mult, float& outR, float& outG, float& outB) const;
};

}  // namespace axolotl
