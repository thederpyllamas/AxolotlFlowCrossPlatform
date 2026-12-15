// Shared CPU-side Renderer3D methods included by GLES, Metal, and Vulkan backends.

namespace axolotl {

void Renderer3D::updateCameraFraming(const GameSimulation& sim, int screenW, int screenH,
                                     float displayDensity) {
#if !defined(AXOLOTL_GFX_VULKAN)
    (void)displayDensity;
#endif
    float sw = static_cast<float>(std::max(1, screenW));
    float sh = static_cast<float>(std::max(1, screenH));
    float aspect = sh / sw;
    float bw = static_cast<float>(sim.boardWidth());
    float bd = static_cast<float>(sim.boardDepth());

    float focusX = 0.0f;
    float focusZ = 11.0f;

    if (sim.isLandscapeLayout()) {
        float qStartX = 0.0f, qFrontZ = 0.0f, qSpacingX = 0.0f, qRowStepZ = 0.0f;
        sim.getQueueLayout(qStartX, qFrontZ, qSpacingX, qRowStepZ);
        int cap = clampVal(sim.dockCapacity(), 1, kMaxDockSlots);
        float dockHalfW = 0.5f * static_cast<float>(cap - 1) * sim.dockSlotSpacing();

        float minX = qStartX - 3.4f;
        float maxX = std::max(bw * 0.5f + 4.8f, dockHalfW + 2.4f);
        float minZ = -(bd * 0.5f + 4.8f);
        float maxZ = std::max(bd * 0.5f + 7.8f, qFrontZ + 2.0f * qRowStepZ + 3.2f);

        focusX = 0.5f * (minX + maxX);
        focusZ = 0.5f * (minZ + maxZ);

        float neededW = (maxX - minX) / 0.90f;
        float neededH = (maxZ - minZ) / 0.78f;
        float worldHeight = std::max(neededH, neededW * aspect);
        camera_.viewportHeight = worldHeight;
        camera_.viewportWidth = worldHeight * (sw / sh);
    } else {
        float neededW = std::max(bw + 6.2f, 30.0f);
        float neededH = (bd + 33.5f) / 0.83f;
        float worldWidth = std::max(neededW, neededH / std::max(0.45f, aspect));
        camera_.viewportWidth = worldWidth;
        camera_.viewportHeight = worldWidth * aspect;
    }

    camera_.nearPlane = 1.0f;
    camera_.farPlane = 300.0f;
    camera_.position = Vec3(focusX, 84.0f, 22.0f + focusZ);
    camera_.target = Vec3(focusX, 0.0f, focusZ);
    camera_.up = Vec3(0.0f, 0.0f, -1.0f);
    camera_.update();

    // Keep Vulkan landscape gaps at a consistent density-independent size.
    float minGapPixels = 1.35f;
#if defined(AXOLOTL_GFX_VULKAN)
    if (sim.isLandscapeLayout()) {
        minGapPixels *= std::max(0.5f, displayDensity);
    }
#endif
    Vec3 viewDelta = camera_.position - camera_.target;
    float viewLen = std::max(1.0f, viewDelta.length());
    float cosTilt = std::fabs(viewDelta.y) / viewLen;
    float pxPerUnitX = static_cast<float>(std::max(1, screenW)) / std::max(1.0f, camera_.viewportWidth);
    float pxPerUnitZ = pxPerUnitX * std::max(0.5f, cosTilt);
    float minGapWorld = minGapPixels / std::max(1.0f, pxPerUnitZ);
    desiredVoxelHalfXZ_ = clampf(0.5f - minGapWorld * 0.5f, 0.415f, 0.455f);
}

float Renderer3D::queuePodAnimatedZ(float frontZ, int rowFromFront, float stepTimer, int startRow) const {
    if (stepTimer <= 0.0f || rowFromFront < startRow) {
        return frontZ + static_cast<float>(rowFromFront) * 5.6f;
    }
    float frac = clampf(stepTimer / GameSimulation::kQueueStepDurationSec, 0.0f, 1.0f);
    float smooth = frac * frac * (3.0f - 2.0f * frac);
    return frontZ + (static_cast<float>(rowFromFront) + smooth) * 5.6f;
}

float Renderer3D::queuePodAlpha(int rowFromFront, float stepTimer, int startRow) const {
    if (stepTimer > 0.0f && rowFromFront >= startRow && rowFromFront == 2) {
        float frac = clampf(stepTimer / GameSimulation::kQueueStepDurationSec, 0.0f, 1.0f);
        float smooth = frac * frac * (3.0f - 2.0f * frac);
        return clampf(1.0f - smooth, 0.0f, 1.0f);
    }
    return 1.0f;
}

Vec3 Renderer3D::projectWorldToScreen(const Vec3& world, float screenW, float screenH) const {
    return camera_.project(world, screenW, screenH);
}

void Renderer3D::getColorOrMystery(const std::array<PaletteColor, kPaletteSize>& palette,
                                   int colorId, float mult, float& outR, float& outG, float& outB) const {
    if (colorId < 0) {
        outR = clampf(0.56f * mult, 0.0f, 1.0f);
        outG = clampf(0.54f * mult, 0.0f, 1.0f);
        outB = clampf(0.74f * mult, 0.0f, 1.0f);
        return;
    }
    int idx = clampVal(colorId, 0, kPaletteSize - 1);
    const PaletteColor& pc = palette[idx];
    outR = clampf(pc.r * mult, 0.0f, 1.0f);
    outG = clampf(pc.g * mult, 0.0f, 1.0f);
    outB = clampf(pc.b * mult, 0.0f, 1.0f);
}

void Renderer3D::getGillAccent(const std::array<PaletteColor, kPaletteSize>& palette,
                               int colorId, float mult, float& outR, float& outG, float& outB) const {
    if (colorId < 0) {
        outR = clampf(0.72f * mult, 0.0f, 1.0f);
        outG = clampf(0.56f * mult, 0.0f, 1.0f);
        outB = clampf(0.86f * mult, 0.0f, 1.0f);
        return;
    }
    int idx = clampVal(colorId, 0, kPaletteSize - 1);
    const PaletteColor& pc = palette[idx];
    float gr = (pc.r > 0.75f && pc.g < 0.6f) ? 0.42f : 1.0f;
    float gg = (pc.r > 0.75f && pc.g < 0.6f) ? 0.88f : 0.36f;
    float gb = (pc.b > 0.7f) ? 0.68f : 0.74f;
    outR = clampf(gr * mult, 0.0f, 1.0f);
    outG = clampf(gg * mult, 0.0f, 1.0f);
    outB = clampf(gb * mult, 0.0f, 1.0f);
}

void Renderer3D::emitFxBox(float cx, float cy, float cz,
                           float sx, float sy, float sz,
                           float yawDeg, float r, float g, float b) {
    if (fxBoxCount_ >= kMaxFxBoxes || sx <= 1e-4f || sy <= 1e-4f || sz <= 1e-4f) return;

    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    float yawRad = yawDeg * (3.1415926535f / 180.0f);
    float cosA = (yawDeg == 0.0f) ? 1.0f : std::cos(yawRad);
    float sinA = (yawDeg == 0.0f) ? 0.0f : std::sin(yawRad);

    uint32_t ri = static_cast<uint32_t>(clampf(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = static_cast<uint32_t>(clampf(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = static_cast<uint32_t>(clampf(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t abgr = 0xFF000000u | (bi << 16) | (gi << 8) | ri;
    float col = 0.0f;
    std::memcpy(&col, &abgr, sizeof(float));

    int base = fxBoxCount_ * kFloatsPerBox;
    ++fxBoxCount_;

    auto putVert = [&](float lx, float ly, float lz, float nx, float ny, float nz) {
        fxVerts_[base++] = cx + lx * cosA + lz * sinA;
        fxVerts_[base++] = cy + ly;
        fxVerts_[base++] = cz - lx * sinA + lz * cosA;
        fxVerts_[base++] = nx;
        fxVerts_[base++] = ny;
        fxVerts_[base++] = nz;
        fxVerts_[base++] = col;
    };

    putVert(-hx, -hy, hz, sinA, 0, cosA);
    putVert(hx, -hy, hz, sinA, 0, cosA);
    putVert(hx, hy, hz, sinA, 0, cosA);
    putVert(-hx, hy, hz, sinA, 0, cosA);

    putVert(hx, -hy, -hz, -sinA, 0, -cosA);
    putVert(-hx, -hy, -hz, -sinA, 0, -cosA);
    putVert(-hx, hy, -hz, -sinA, 0, -cosA);
    putVert(hx, hy, -hz, -sinA, 0, -cosA);

    putVert(hx, -hy, hz, cosA, 0, -sinA);
    putVert(hx, -hy, -hz, cosA, 0, -sinA);
    putVert(hx, hy, -hz, cosA, 0, -sinA);
    putVert(hx, hy, hz, cosA, 0, -sinA);

    putVert(-hx, -hy, -hz, -cosA, 0, sinA);
    putVert(-hx, -hy, hz, -cosA, 0, sinA);
    putVert(-hx, hy, hz, -cosA, 0, sinA);
    putVert(-hx, hy, -hz, -cosA, 0, sinA);

    putVert(-hx, hy, hz, 0, 1, 0);
    putVert(hx, hy, hz, 0, 1, 0);
    putVert(hx, hy, -hz, 0, 1, 0);
    putVert(-hx, hy, -hz, 0, 1, 0);

    putVert(-hx, -hy, -hz, 0, -1, 0);
    putVert(hx, -hy, -hz, 0, -1, 0);
    putVert(hx, -hy, hz, 0, -1, 0);
    putVert(-hx, -hy, hz, 0, -1, 0);
}

}  // namespace axolotl
