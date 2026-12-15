#pragma once

#include "GameTypes.hpp"
#include "../math/Math3D.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace axolotl {

static constexpr int kFloatsPerVertex = 7;

struct PoppingVoxel {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float age = 0.0f;
    float duration = 0.20f;
    uint8_t colorId = 1;
};

class GameSimulation {
public:
    GameSimulation();

    void setManifest(std::vector<ManifestEntry> entries);
    bool loadLevel(const LevelDef& level);
    void restartLevel();

    void step(float dt);

    // Player actions
    bool tapQueueColumn(int colIndex);
    bool activateBubbleShuffle();

    // Accessors
    int levelCount() const { return static_cast<int>(manifest_.size()); }
    int currentLevelId() const { return currentLevel_.id; }
    int currentSourceId() const { return currentLevel_.sourceId; }
    const std::string& currentGrade() const { return currentLevel_.grade; }
    const LevelDef& currentLevel() const { return currentLevel_; }
    const std::array<PaletteColor, kPaletteSize>& palette() const { return palette_; }
    void setPaletteColor(uint8_t id, const PaletteColor& col) {
        if (id < kPaletteSize) palette_[id] = col;
    }
    void setPalette(const std::array<PaletteColor, kPaletteSize>& pal) {
        palette_ = pal;
    }

    GamePhase phase() const { return phase_; }
    bool isLevelFailed() const { return phase_ == GamePhase::REEF_JAM; }
    bool isLevelWon() const { return phase_ == GamePhase::STAGE_COMPLETE; }
    int boardWidth() const { return width_; }
    int boardDepth() const { return depth_; }
    int colCount() const { return colCount_; }
    int aliveVoxels() const { return aliveVoxels_; }
    int totalVoxels() const { return totalVoxels_; }
    int totalKeys() const { return totalKeys_; }
    int keysCollected() const { return keysCollected_; }
    int comboCount() const { return comboCount_; }
    int dockCapacity() const { return std::min(kMaxDockSlots, kBaseDockSlots + extraDockSlots_); }
    int activeSlotCount() const;
    int totalQueuedPods() const;
    float laneSpacing() const;
    float dockSlotSpacing() const;
    static constexpr float kQueueStepDurationSec = 0.26f;
    void setLandscapeLayout(bool landscape) { landscapeLayout_ = landscape; }
    bool isLandscapeLayout() const { return landscapeLayout_; }
    void getQueueLayout(float& outStartX, float& outFrontZ, float& outSpacingX, float& outRowStepZ) const;
    bool consumeQueueDirty() { bool d = queueDirty_; queueDirty_ = false; return d; }
    bool shuffleUsed() const { return shuffleUsed_; }
    float shuffleAnimTimer() const { return shuffleAnimTimer_; }
    float slotPopAnimTimer() const { return slotPopAnimTimer_; }
    int newestSlotIndex() const { return newestSlotIndex_; }
    const std::array<float, kMaxQueues>& queueStepTimers() const { return queueStepTimers_; }
    const std::array<int, kMaxQueues>& queueStepStartRows() const { return queueStepStartRows_; }
    const PowerUpCharges& powerUpCharges() const { return powerUpCharges_; }
    void setPowerUpCharges(const PowerUpCharges& charges) { powerUpCharges_ = charges; }

    // Power-ups / Boosters
    bool canUseAddTray() const;
    bool canUseHandPick() const;
    bool canUseShuffle() const;
    bool canUseSuperShooter() const;
    bool useAddTray();
    bool useHandPick(int colIndex, int rowIndex);
    bool useShuffle();
    bool useSuperShooter(uint8_t targetColorId);
    uint8_t voxelColorAt(int gx, int gz) const;
    bool hasColorOnBoard(uint8_t colorId) const;
    std::string levelDiagnosticsSummary() const;

    static StageScoreBreakdown computeStageScore(int totalVoxels, int boardWidth, int boardDepth,
                                                 float countedTimeSec, int powerUpsUsed, bool retriedThisStage);

    Vec3 holeWorldPos() const { return Vec3(holeWorldX_, 0.0f, holeWorldZ_); }
    float holeArcT() const { return holeArcT_; }
    Vec3 dockSlotWorldPos(int slot) const;
    Vec3 queuePodWorldPos(int col, int rowFromFront) const;
    void evaluateTrackPosition(float t, float& outX, float& outZ, float& outYaw) const;

    const std::array<VoxelCell, kMaxCells>& grid() const { return grid_; }
    const std::array<std::vector<PodDef>, kMaxQueues>& queues() const { return queues_; }
    const std::array<AxolotlUnit, kMaxAxolotls>& units() const { return units_; }
    const std::array<PoppingVoxel, 64>& poppingVoxels() const { return poppingVoxels_; }

    std::vector<SoundEvent> drainSoundEvents();
    void drainSoundEvents(std::vector<SoundEvent>& out);
    int drainHapticTicks();

    bool rebuildVoxelMeshIfDirty(std::vector<float>& outVertices, std::vector<int16_t>& outIndices);
    void setVoxelHalfXZ(float halfXZ);
    void markMeshDirty() { meshDirty_ = true; }

    bool hasExposedColor(uint8_t colorId) const;
    bool isChainReady(int colIndex) const;

private:
    std::vector<ManifestEntry> manifest_;
    std::array<PaletteColor, kPaletteSize> palette_{};
    LevelDef currentLevel_;

    int width_ = 40;
    int depth_ = 55;
    int colCount_ = 5;
    int aliveVoxels_ = 0;
    int totalVoxels_ = 0;
    int totalKeys_ = 0;
    int keysCollected_ = 0;
    int extraDockSlots_ = 0;
    bool shuffleUsed_ = false;
    uint32_t shuffleRng_ = 1337u;
    float shuffleAnimTimer_ = 0.0f;
    float slotPopAnimTimer_ = 0.0f;
    int newestSlotIndex_ = -1;
    std::array<float, kMaxQueues> queueStepTimers_{};
    std::array<int, kMaxQueues> queueStepStartRows_{};
    PowerUpCharges powerUpCharges_{};
    GamePhase phase_ = GamePhase::PLAYING;

    float trackHalfW_ = 22.0f;
    float trackHalfD_ = 29.5f;
    float trackPerimeter_ = 206.0f;
    float holeArcT_ = 0.0f;
    float holeWorldX_ = 0.0f;
    float holeWorldZ_ = 0.0f;

    int comboCount_ = 0;
    float comboResetTimer_ = 0.0f;
    bool meshDirty_ = true;
    bool queueDirty_ = true;
    bool landscapeLayout_ = false;
    float voxelHalfXZ_ = 0.455f;

    std::array<VoxelCell, kMaxCells> grid_{};
    mutable bool reachabilityDirty_ = true;
    mutable uint32_t exposedColorMask_ = 0;
    mutable std::array<uint8_t, (kMaxGridW + 2) * (kMaxGridD + 2)> outsideReachable_{};
    mutable std::array<int, (kMaxGridW + 2) * (kMaxGridD + 2)> bfsParent_{};
    mutable std::array<int, (kMaxGridW + 2) * (kMaxGridD + 2)> bfsQueue_{};
    std::array<std::vector<PodDef>, kMaxQueues> queues_{};
    std::array<AxolotlUnit, kMaxAxolotls> units_{};
    std::array<PoppingVoxel, 64> poppingVoxels_{};

    std::vector<SoundEvent> soundEvents_;
    int pendingHaptics_ = 0;

    int cellIdx(int x, int z) const { return (depth_ - 1 - z) * width_ + x; }
    bool inBounds(int x, int z) const { return x >= 0 && x < width_ && z >= 0 && z < depth_; }
    int navW() const { return width_ + 2; }
    int navD() const { return depth_ + 2; }
    int navIdx(int nx, int nz) const { return nz * (width_ + 2) + nx; }
    bool isNavInBounds(int nx, int nz) const { return nx >= 0 && nx < width_ + 2 && nz >= 0 && nz < depth_ + 2; }
    bool isNavPerimeter(int nx, int nz) const { return nx == 0 || nx == width_ + 1 || nz == 0 || nz == depth_ + 1; }
    bool isNavWalkable(int nx, int nz) const;
    Vec3 navToWorld(int nx, int nz) const;
    float perimeterNavToTrackT(int nx, int nz) const;
    void recomputeOutsideReachable() const;
    void releaseUnitClaim(int unitIdx);
    void triggerQueueStepAnim(int colIndex, int startRow);

    bool findPathToNearestExposedTarget(int unitIdx);
    bool findPathToExitPerimeter(int unitIdx, bool preferSouthDock);
    void beginSnapAtTarget(int unitIdx);

    void initPalette();
    void updateGeometryMetrics();
    void resetUnitKeepCapacity(AxolotlUnit& u);
    int allocateUnitSlot();
    int countActiveTrackUnits() const;
    int countDockedUnits() const;
    int firstFreeDockSlot() const;
    void revealFrontQuestionPods();
    void decrementFreezeCounters();
    void spawnPodAt(int colIndex, int rowIndex, int assignedDockSlot, float entryJitterT);
    void spawnPodFromColumn(int colIndex, int assignedDockSlot, float entryJitterT);

    void popVoxelAt(int gx, int gz);
    void unlockAllWalls();
    void wakeMatchingDockedUnits();
    void evaluateWinOrJam();
    void reevaluateFailState();

    void spawnPoppingVoxel(int gx, int gz, uint8_t colorId);
    void emitSound(SoundCue cue, int step = 0, int maxBites = 1, uint8_t colorId = 0);
};

}  // namespace axolotl
