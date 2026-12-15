#include "GameSimulation.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace axolotl {
namespace {

constexpr float kPi = 3.1415926535f;
constexpr float kTrackOffsetFromBoard = 2.0f;
constexpr float kSwimSpeedWorld = 24.0f;
constexpr float kDiveSpeedWorld = 34.0f;

inline float packAbgrFloat(float r, float g, float b) {
    uint32_t ri = static_cast<uint32_t>(clampf(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = static_cast<uint32_t>(clampf(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = static_cast<uint32_t>(clampf(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t abgr = 0xFE000000u | (bi << 16) | (gi << 8) | ri;
    float out = 0.0f;
    std::memcpy(&out, &abgr, sizeof(float));
    return out;
}

}  // namespace

GameSimulation::GameSimulation() {
    initPalette();
    soundEvents_.reserve(32);
    for (auto& u : units_) {
        u.path.reserve(64);
    }
}

void GameSimulation::initPalette() {
    // Explicit deterministic Color Palette Registry matching level_color_palettes.json:
    // colorId -> { id, base(r,g,b), highlight(hr,hg,hb), shadow(sr,sg,sb), emissive(er,eg,eb), name, hex }
    auto setColHex = [&](int id, const char* hex, float r, float g, float b, const char* name) {
        float hr = clampf(r * 1.12f + 0.05f, 0.0f, 1.0f);
        float hg = clampf(g * 1.12f + 0.05f, 0.0f, 1.0f);
        float hb = clampf(b * 1.12f + 0.05f, 0.0f, 1.0f);
        float sr = clampf(r * 0.80f, 0.0f, 1.0f);
        float sg = clampf(g * 0.78f, 0.0f, 1.0f);
        float sb = clampf(b * 0.84f, 0.0f, 1.0f);
        float er = r * 0.06f;
        float eg = g * 0.06f;
        float eb = b * 0.06f;
        palette_[id] = PaletteColor{
            static_cast<uint8_t>(id), r, g, b, hr, hg, hb, sr, sg, sb, er, eg, eb, name, hex
        };
    };
    setColHex( 0, "#000000", 0.0000f, 0.0000f, 0.0000f, "Empty");
    setColHex( 1, "#afe25f", 0.6863f, 0.8863f, 0.3725f, "Lime Green");
    setColHex( 2, "#31d487", 0.1922f, 0.8314f, 0.5294f, "Mint Emerald");
    setColHex( 3, "#58e22e", 0.3451f, 0.8863f, 0.1804f, "Grass Green");
    setColHex( 4, "#0e8f04", 0.0549f, 0.5608f, 0.0157f, "Forest Green");
    setColHex( 5, "#25c3ff", 0.1451f, 0.7647f, 1.0000f, "Sky Cyan");
    setColHex( 6, "#2356ff", 0.1373f, 0.3373f, 1.0000f, "Cobalt Blue");
    setColHex( 7, "#b2dafc", 0.6980f, 0.8549f, 0.9882f, "Ice Pastel Blue");
    setColHex( 8, "#358afe", 0.2078f, 0.5412f, 0.9961f, "Cerulean Blue");
    setColHex( 9, "#2ffffa", 0.1843f, 1.0000f, 0.9804f, "Electric Aqua");
    setColHex(10, "#ff876a", 1.0000f, 0.5294f, 0.4157f, "Coral Peach");
    setColHex(11, "#f68ef7", 0.9647f, 0.5569f, 0.9686f, "Orchid Pink");
    setColHex(12, "#ed0202", 0.9294f, 0.0078f, 0.0078f, "Crimson Red");
    setColHex(13, "#e72662", 0.9059f, 0.1490f, 0.3843f, "Raspberry Pink");
    setColHex(14, "#8f3c26", 0.5608f, 0.2353f, 0.1490f, "Rust Brown");
    setColHex(15, "#ba0155", 0.7294f, 0.0039f, 0.3333f, "Berry Wine");
    setColHex(16, "#fe4059", 0.9961f, 0.2510f, 0.3490f, "Watermelon Red");
    setColHex(17, "#9f55f2", 0.6235f, 0.3333f, 0.9490f, "Violet Purple");
    setColHex(18, "#e935ef", 0.9137f, 0.2078f, 0.9373f, "Fuchsia Magenta");
    setColHex(19, "#5d038c", 0.3647f, 0.0118f, 0.5490f, "Deep Purple");
    setColHex(20, "#ffbf95", 1.0000f, 0.7490f, 0.5843f, "Apricot Peach");
    setColHex(21, "#fff525", 1.0000f, 0.9608f, 0.1451f, "Canary Yellow");
    setColHex(22, "#ff961b", 1.0000f, 0.5882f, 0.1059f, "Tangerine Orange");
    setColHex(23, "#d04e2f", 0.8157f, 0.3059f, 0.1843f, "Burnt Amber");
    setColHex(24, "#c86a69", 0.7843f, 0.4157f, 0.4118f, "Rose Clay");
    setColHex(25, "#626262", 0.3843f, 0.3843f, 0.3843f, "Slate Gray");
    setColHex(26, "#272727", 0.1529f, 0.1529f, 0.1529f, "Charcoal Black");
    setColHex(27, "#efeee3", 0.9373f, 0.9333f, 0.8902f, "Warm Cream");
}

void GameSimulation::setManifest(std::vector<ManifestEntry> entries) {
    manifest_ = std::move(entries);
}

bool GameSimulation::loadLevel(const LevelDef& level) {
    currentLevel_ = level;
    initPalette();
    if (level.hasCustomPalette) {
        for (int i = 1; i < kPaletteSize; ++i) {
            if (level.customPalette[i].id != 0) {
                palette_[i] = level.customPalette[i];
            }
        }
    }
    width_ = clampVal(level.width, 4, kMaxGridW);
    depth_ = clampVal(level.depth, 4, kMaxGridD);
    colCount_ = clampVal(level.colCount, 1, kMaxQueues);

    grid_.fill(VoxelCell{});
    aliveVoxels_ = 0;
    totalKeys_ = level.totalKeys;
    keysCollected_ = 0;

    for (int z = 0; z < depth_; ++z) {
        for (int x = 0; x < width_; ++x) {
            int idx = cellIdx(x, z);
            if (idx >= static_cast<int>(level.picColors.size())) continue;
            int8_t pc = level.picColors[idx];
            bool isWall = (idx < static_cast<int>(level.wallMask.size())) && (level.wallMask[idx] != 0);
            bool hasKey = (idx < static_cast<int>(level.keyMask.size())) && (level.keyMask[idx] != 0);
            bool isMyst = (idx < static_cast<int>(level.questionMask.size())) && (level.questionMask[idx] != 0);

            if (isWall) {
                grid_[idx].colorId = 24;
                grid_[idx].height = 2;
                grid_[idx].isWall = true;
            } else if (pc > 0) {
                grid_[idx].colorId = static_cast<uint8_t>(clampVal<int>(pc, 1, kPaletteSize - 1));
                grid_[idx].height = 1;
                grid_[idx].hasKey = hasKey;
                grid_[idx].isMystery = isMyst;
                ++aliveVoxels_;
            }
        }
    }
    totalVoxels_ = aliveVoxels_;

    for (auto& q : queues_) q.clear();
    for (int c = 0; c < colCount_ && c < static_cast<int>(level.queues.size()); ++c) {
        queues_[c] = level.queues[c];
    }
    revealFrontQuestionPods();

    for (auto& u : units_) resetUnitKeepCapacity(u);
    poppingVoxels_.fill(PoppingVoxel{});
    soundEvents_.clear();
    pendingHaptics_ = 0;

    extraDockSlots_ = 0;
    shuffleUsed_ = false;
    shuffleRng_ = 1337u + static_cast<uint32_t>(level.id) * 97u;
    shuffleAnimTimer_ = 0.0f;
    slotPopAnimTimer_ = 0.0f;
    newestSlotIndex_ = -1;
    queueStepTimers_.fill(0.0f);
    queueStepStartRows_.fill(0);
    comboCount_ = 0;
    comboResetTimer_ = 0.0f;
    phase_ = GamePhase::PLAYING;
    meshDirty_ = true;
    queueDirty_ = true;
    reachabilityDirty_ = true;

    updateGeometryMetrics();
    recomputeOutsideReachable();
    return true;
}

void GameSimulation::restartLevel() {
    loadLevel(currentLevel_);
}

void GameSimulation::updateGeometryMetrics() {
    trackHalfW_ = width_ * 0.5f + kTrackOffsetFromBoard;
    trackHalfD_ = depth_ * 0.5f + kTrackOffsetFromBoard;
    trackPerimeter_ = 4.0f * (trackHalfW_ + trackHalfD_);

    int side = ((currentLevel_.hole.side % 4) + 4) % 4;
    float localRatio = clampf(std::fmod(currentLevel_.hole.t * 4.0f, 1.0f), 0.20f, 0.80f);
    holeArcT_ = (static_cast<float>(side) + localRatio) * 0.25f;

    float hx = 0.0f, hz = 0.0f, yaw = 0.0f;
    evaluateTrackPosition(holeArcT_, hx, hz, yaw);
    float outward = (side == 2) ? 0.95f : 1.55f;
    switch (side) {
        case 0: hz -= outward; break;
        case 1: hx += outward; break;
        case 2: hz += outward; break;
        case 3: hx -= outward; break;
    }
    holeWorldX_ = hx;
    holeWorldZ_ = hz;
}

void GameSimulation::evaluateTrackPosition(float t, float& outX, float& outZ, float& outYaw) const {
    float wrapped = t - std::floor(t);
    float segLenW = 2.0f * trackHalfW_;
    float segLenD = 2.0f * trackHalfD_;
    float d = wrapped * trackPerimeter_;

    if (d < segLenW) {
        outX = lerp(-trackHalfW_, trackHalfW_, d / segLenW);
        outZ = -trackHalfD_;
        outYaw = 0.0f;
    } else if (d < segLenW + segLenD) {
        outX = trackHalfW_;
        outZ = lerp(-trackHalfD_, trackHalfD_, (d - segLenW) / segLenD);
        outYaw = -kPi * 0.5f;
    } else if (d < 2.0f * segLenW + segLenD) {
        outX = lerp(trackHalfW_, -trackHalfW_, (d - segLenW - segLenD) / segLenW);
        outZ = trackHalfD_;
        outYaw = kPi;
    } else {
        outX = -trackHalfW_;
        outZ = lerp(trackHalfD_, -trackHalfD_, (d - 2.0f * segLenW - segLenD) / segLenD);
        outYaw = kPi * 0.5f;
    }
}

float GameSimulation::laneSpacing() const {
    return clampf(static_cast<float>(width_) * 0.165f, 4.2f, 6.4f);
}

float GameSimulation::dockSlotSpacing() const {
    int cap = dockCapacity();
    if (cap <= 1) return laneSpacing();
    float maxSpan = std::max(26.0f, static_cast<float>(width_) + 4.0f);
    return clampf(maxSpan / static_cast<float>(cap - 1), 3.8f, laneSpacing());
}

int GameSimulation::totalQueuedPods() const {
    int total = 0;
    for (int c = 0; c < colCount_; ++c) {
        total += static_cast<int>(queues_[c].size());
    }
    return total;
}

std::string GameSimulation::levelDiagnosticsSummary() const {
    std::string cols;
    for (size_t i = 0; i < currentLevel_.uniqueColorIds.size(); ++i) {
        if (i > 0) cols += ",";
        cols += std::to_string(currentLevel_.uniqueColorIds[i]);
    }
    return "Level " + std::to_string(currentLevel_.id) +
           " | grid=" + std::to_string(width_) + "x" + std::to_string(depth_) +
           " | activeVoxels=" + std::to_string(totalVoxels_) +
           " | colors=[" + cols + "]" +
           " | fallback=" + (currentLevel_.usedFallbackColor ? "true" : "false");
}

StageScoreBreakdown GameSimulation::computeStageScore(int totalVoxels, int boardWidth, int boardDepth,
                                                      float countedTimeSec, int powerUpsUsed, bool retriedThisStage) {
    StageScoreBreakdown out;
    int safeVoxels = std::max(1, totalVoxels);
    int safeArea = std::max(16, boardWidth * boardDepth);

    out.baseScore = safeVoxels * 10 + safeArea / 4;

    float parSec = 15.0f + static_cast<float>(safeVoxels) * 0.45f;
    float clampedTime = std::max(0.0f, countedTimeSec);
    out.parTimeSec = static_cast<int>(std::round(parSec));
    out.countedTimeSec = static_cast<int>(std::round(clampedTime));

    float parRemainingFrac = clampf((parSec - clampedTime) / parSec, 0.0f, 1.0f);
    out.timeBonus = static_cast<int>(std::round(static_cast<float>(out.baseScore) * 0.70f * parRemainingFrac));

    int usedClamped = clampVal(powerUpsUsed, 0, 3);
    float cleanFrac = static_cast<float>(3 - usedClamped) / 3.0f;
    float maxNoBooster = std::max(120.0f, static_cast<float>(out.baseScore) * 0.35f);
    out.noBoosterBonus = static_cast<int>(std::round(maxNoBooster * cleanFrac));

    out.firstTryBonus = retriedThisStage ? 0 : static_cast<int>(std::round(static_cast<float>(out.baseScore) * 0.25f));

    out.totalScore = std::max(1, out.baseScore + out.timeBonus + out.noBoosterBonus + out.firstTryBonus);

    int twoStarThreshold = static_cast<int>(std::round(static_cast<float>(out.baseScore) * 1.45f));
    int threeStarThreshold = static_cast<int>(std::round(static_cast<float>(out.baseScore) * 1.90f));
    if (out.totalScore >= threeStarThreshold) {
        out.earnedStars = 3;
    } else if (out.totalScore >= twoStarThreshold) {
        out.earnedStars = 2;
    } else {
        out.earnedStars = 1;
    }

    return out;
}

Vec3 GameSimulation::dockSlotWorldPos(int slot) const {
    int cap = dockCapacity();
    float spacing = dockSlotSpacing();
    float startX = -0.5f * static_cast<float>(cap - 1) * spacing;
    return {startX + slot * spacing, 0.10f, trackHalfD_ + 3.8f};
}

void GameSimulation::getQueueLayout(float& outStartX, float& outFrontZ, float& outSpacingX, float& outRowStepZ) const {
    outSpacingX = laneSpacing();
    outRowStepZ = 5.6f;
    if (landscapeLayout_) {
        float queueSpanX = static_cast<float>(std::max(0, colCount_ - 1)) * outSpacingX;
        float queueRightX = -(trackHalfW_ + 5.8f);
        outStartX = queueRightX - queueSpanX;
        outFrontZ = -4.2f;
    } else {
        outStartX = -0.5f * static_cast<float>(colCount_ - 1) * outSpacingX;
        outFrontZ = trackHalfD_ + 8.4f;
    }
}

Vec3 GameSimulation::queuePodWorldPos(int col, int rowFromFront) const {
    float startX = 0.0f, frontZ = 0.0f, spacingX = 0.0f, rowStepZ = 0.0f;
    getQueueLayout(startX, frontZ, spacingX, rowStepZ);
    return {startX + col * spacingX, 0.25f, frontZ + rowFromFront * rowStepZ};
}

void GameSimulation::revealFrontQuestionPods() {
    for (int c = 0; c < colCount_; ++c) {
        if (!queues_[c].empty() && queues_[c][0].isQuestion) {
            queues_[c][0].isQuestion = false;
            queueDirty_ = true;
        }
    }
}

void GameSimulation::decrementFreezeCounters() {
    for (int c = 0; c < colCount_; ++c) {
        for (auto& pod : queues_[c]) {
            if (pod.freezeCount > 0) {
                --pod.freezeCount;
                queueDirty_ = true;
            }
        }
    }
}

bool GameSimulation::isChainReady(int colIndex) const {
    if (colIndex < 0 || colIndex >= colCount_ || queues_[colIndex].empty()) return false;
    int cid = queues_[colIndex][0].chainId;
    if (cid <= 0) return true;
    for (int c = 0; c < colCount_; ++c) {
        if (c == colIndex || queues_[c].empty()) continue;
        if (queues_[c][0].chainId == cid) return true;
    }
    // Also allow if partner was somehow already consumed
    for (int c = 0; c < colCount_; ++c) {
        for (size_t r = 1; r < queues_[c].size(); ++r) {
            if (queues_[c][r].chainId == cid) return false;
        }
    }
    return true;
}

bool GameSimulation::activateBubbleShuffle() {
    return useAddTray();
}

bool GameSimulation::canUseAddTray() const {
    return powerUpCharges_.addTray > 0 &&
           phase_ != GamePhase::STAGE_COMPLETE &&
           dockCapacity() < kMaxDockSlots;
}

bool GameSimulation::canUseHandPick() const {
    if (powerUpCharges_.hand <= 0 || phase_ == GamePhase::STAGE_COMPLETE) return false;
    if (activeSlotCount() >= dockCapacity()) return false;
    for (int c = 0; c < colCount_; ++c) {
        for (const auto& pod : queues_[c]) {
            if (pod.freezeCount == 0) return true;
        }
    }
    return false;
}

bool GameSimulation::canUseShuffle() const {
    return powerUpCharges_.shuffle > 0 &&
           phase_ != GamePhase::STAGE_COMPLETE &&
           totalQueuedPods() >= 2;
}

bool GameSimulation::canUseSuperShooter() const {
    return powerUpCharges_.superShooter > 0 &&
           phase_ != GamePhase::STAGE_COMPLETE &&
           aliveVoxels_ > 0;
}

bool GameSimulation::useAddTray() {
    if (!canUseAddTray()) return false;
    --powerUpCharges_.addTray;
    ++extraDockSlots_;
    shuffleUsed_ = true;
    newestSlotIndex_ = dockCapacity() - 1;
    slotPopAnimTimer_ = 0.45f;

    wakeMatchingDockedUnits();
    reevaluateFailState();
    emitSound(SoundCue::BOOSTER_TRIGGER);
    ++pendingHaptics_;
    return true;
}

bool GameSimulation::useHandPick(int colIndex, int rowIndex) {
    if (powerUpCharges_.hand <= 0 || phase_ == GamePhase::STAGE_COMPLETE) return false;
    if (colIndex < 0 || colIndex >= colCount_) return false;
    if (rowIndex < 0 || rowIndex >= static_cast<int>(queues_[colIndex].size())) return false;

    const PodDef picked = queues_[colIndex][rowIndex];
    if (picked.freezeCount > 0) return false;

    int partnerCol = -1;
    int partnerRow = -1;
    if (picked.chainId > 0) {
        for (int c = 0; c < colCount_; ++c) {
            for (int r = 0; r < static_cast<int>(queues_[c].size()); ++r) {
                if (c == colIndex && r == rowIndex) continue;
                if (queues_[c][r].chainId == picked.chainId) {
                    if (queues_[c][r].freezeCount > 0) return false;
                    partnerCol = c;
                    partnerRow = r;
                    break;
                }
            }
            if (partnerCol >= 0) break;
        }
    }

    int neededSlots = (partnerCol >= 0) ? 2 : 1;
    if (activeSlotCount() + neededSlots > dockCapacity()) return false;

    int slotA = firstFreeDockSlot();
    if (slotA < 0) return false;

    --powerUpCharges_.hand;

    // If partner is in same column at a larger index, erase larger index first so smaller index stays valid
    if (partnerCol == colIndex && partnerRow > rowIndex) {
        spawnPodAt(colIndex, rowIndex, slotA, 0.0f);
        int adjustedPartnerRow = partnerRow - 1;
        int slotB = firstFreeDockSlot();
        if (slotB >= 0 && adjustedPartnerRow >= 0 && adjustedPartnerRow < static_cast<int>(queues_[colIndex].size())) {
            spawnPodAt(colIndex, adjustedPartnerRow, slotB, -0.015f);
        }
    } else {
        spawnPodAt(colIndex, rowIndex, slotA, 0.0f);
        if (partnerCol >= 0) {
            int slotB = firstFreeDockSlot();
            if (slotB >= 0) {
                spawnPodAt(partnerCol, partnerRow, slotB, -0.015f);
            }
        }
    }

    decrementFreezeCounters();
    revealFrontQuestionPods();
    reevaluateFailState();
    emitSound(SoundCue::BOOSTER_TRIGGER);
    ++pendingHaptics_;
    return true;
}

bool GameSimulation::useShuffle() {
    if (!canUseShuffle()) return false;

    std::vector<PodDef> pool;
    std::array<int, kMaxQueues> colSizes{};
    for (int c = 0; c < colCount_; ++c) {
        colSizes[c] = static_cast<int>(queues_[c].size());
        for (const auto& pod : queues_[c]) {
            pool.push_back(pod);
        }
    }
    if (pool.size() < 2) return false;

    --powerUpCharges_.shuffle;

    auto nextRand = [&]() -> uint32_t {
        uint32_t x = shuffleRng_;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        shuffleRng_ = x ? x : 2463534242u;
        return shuffleRng_;
    };

    std::vector<PodDef> orig = pool;
    for (int attempt = 0; attempt < 4; ++attempt) {
        for (int i = static_cast<int>(pool.size()) - 1; i > 0; --i) {
            int j = static_cast<int>(nextRand() % static_cast<uint32_t>(i + 1));
            std::swap(pool[i], pool[j]);
        }
        bool changed = false;
        for (size_t i = 0; i < pool.size(); ++i) {
            if (pool[i].colorId != orig[i].colorId || pool[i].bites != orig[i].bites) {
                changed = true;
                break;
            }
        }
        if (changed) break;
    }

    size_t cursor = 0;
    for (int c = 0; c < colCount_; ++c) {
        queues_[c].clear();
        for (int r = 0; r < colSizes[c] && cursor < pool.size(); ++r) {
            queues_[c].push_back(pool[cursor++]);
        }
    }

    revealFrontQuestionPods();
    queueDirty_ = true;
    shuffleAnimTimer_ = 0.42f;
    reevaluateFailState();
    emitSound(SoundCue::BOOSTER_TRIGGER);
    ++pendingHaptics_;
    return true;
}

uint8_t GameSimulation::voxelColorAt(int gx, int gz) const {
    if (!inBounds(gx, gz)) return 0;
    const VoxelCell& cell = grid_[cellIdx(gx, gz)];
    if (cell.height == 0 || cell.isWall) return 0;
    return cell.colorId;
}

bool GameSimulation::hasColorOnBoard(uint8_t colorId) const {
    if (colorId == 0) return false;
    for (int z = 0; z < depth_; ++z) {
        for (int x = 0; x < width_; ++x) {
            const VoxelCell& c = grid_[cellIdx(x, z)];
            if (c.height > 0 && !c.isWall && c.colorId == colorId) return true;
        }
    }
    return false;
}

bool GameSimulation::useSuperShooter(uint8_t targetColorId) {
    if (powerUpCharges_.superShooter <= 0 || phase_ == GamePhase::STAGE_COMPLETE) return false;
    if (targetColorId < 1 || targetColorId >= kPaletteSize) return false;
    if (!hasColorOnBoard(targetColorId)) return false;

    --powerUpCharges_.superShooter;

    // Blast all matching voxels of targetColorId on the board
    for (int gz = 0; gz < depth_; ++gz) {
        for (int gx = 0; gx < width_; ++gx) {
            const VoxelCell& c = grid_[cellIdx(gx, gz)];
            if (c.height > 0 && !c.isWall && c.colorId == targetColorId) {
                popVoxelAt(gx, gz);
            }
        }
    }

    // Complete & release any active or docked axolotls tied to targetColorId, freeing their slots
    for (int i = 0; i < kMaxAxolotls; ++i) {
        AxolotlUnit& u = units_[i];
        if (u.state != UnitState::INACTIVE &&
            u.state != UnitState::DIVING_TO_HOLE &&
            u.colorId == targetColorId) {
            releaseUnitClaim(i);
            u.remainingBites = 0;
            u.dockSlot = -1;
            u.tongue.active = false;
            u.hasHuntTarget = false;
            u.returningToDock = false;
            u.path.clear();
            u.pathIndex = 0;
            u.state = UnitState::DIVING_TO_HOLE;
            u.holeDiveLeaping = false;
        }
    }

    // Remove queued pods of the blasted color since all matching pixels were cleared
    for (int c = 0; c < colCount_; ++c) {
        auto& q = queues_[c];
        int firstRemoved = -1;
        int idxRow = 0;
        for (auto it = q.begin(); it != q.end();) {
            if (it->colorId == targetColorId) {
                if (firstRemoved < 0) firstRemoved = idxRow;
                it = q.erase(it);
            } else {
                ++it;
            }
            ++idxRow;
        }
        if (firstRemoved >= 0) {
            triggerQueueStepAnim(c, firstRemoved);
            queueDirty_ = true;
        }
    }

    recomputeOutsideReachable();
    revealFrontQuestionPods();
    wakeMatchingDockedUnits();
    reevaluateFailState();
    evaluateWinOrJam();
    emitSound(SoundCue::BOOSTER_TRIGGER, 0, targetColorId);
    ++pendingHaptics_;
    return true;
}

int GameSimulation::allocateUnitSlot() {
    for (int i = 0; i < kMaxAxolotls; ++i) {
        if (units_[i].state == UnitState::INACTIVE) return i;
    }
    return -1;
}

int GameSimulation::countActiveTrackUnits() const {
    int count = 0;
    for (const auto& u : units_) {
        if (u.state == UnitState::LAUNCHING || u.state == UnitState::SWIMMING ||
            u.state == UnitState::SNAPPING || u.state == UnitState::DIVING_TO_HOLE) {
            ++count;
        }
    }
    return count;
}

int GameSimulation::countDockedUnits() const {
    int count = 0;
    for (const auto& u : units_) {
        if (u.state == UnitState::DOCKED) ++count;
    }
    return count;
}

int GameSimulation::activeSlotCount() const {
    int count = 0;
    for (const auto& u : units_) {
        if (u.state != UnitState::INACTIVE && u.state != UnitState::DIVING_TO_HOLE && u.dockSlot >= 0) {
            ++count;
        }
    }
    return count;
}

int GameSimulation::firstFreeDockSlot() const {
    int cap = dockCapacity();
    std::array<bool, kMaxDockSlots> used{};
    for (const auto& u : units_) {
        if (u.state != UnitState::INACTIVE && u.state != UnitState::DIVING_TO_HOLE &&
            u.dockSlot >= 0 && u.dockSlot < cap) {
            used[u.dockSlot] = true;
        }
    }
    for (int s = 0; s < cap; ++s) {
        if (!used[s]) return s;
    }
    return -1;
}

void GameSimulation::triggerQueueStepAnim(int colIndex, int startRow) {
    if (colIndex < 0 || colIndex >= colCount_) return;
    queueStepTimers_[colIndex] = kQueueStepDurationSec;
    queueStepStartRows_[colIndex] = std::max(0, startRow);
}

bool GameSimulation::isNavWalkable(int nx, int nz) const {
    if (!isNavInBounds(nx, nz)) return false;
    if (isNavPerimeter(nx, nz)) return true;
    int gx = nx - 1;
    int gz = nz - 1;
    const VoxelCell& c = grid_[cellIdx(gx, gz)];
    return c.height == 0 && !c.isWall;
}

Vec3 GameSimulation::navToWorld(int nx, int nz) const {
    float wx = 0.0f;
    if (nx <= 0) wx = -trackHalfW_;
    else if (nx >= width_ + 1) wx = trackHalfW_;
    else wx = static_cast<float>(nx - 1) - width_ * 0.5f + 0.5f;

    float wz = 0.0f;
    if (nz <= 0) wz = -trackHalfD_;
    else if (nz >= depth_ + 1) wz = trackHalfD_;
    else wz = static_cast<float>(nz - 1) - depth_ * 0.5f + 0.5f;

    return {wx, 0.35f, wz};
}

float GameSimulation::perimeterNavToTrackT(int nx, int nz) const {
    Vec3 wp = navToWorld(nx, nz);
    float segLenW = 2.0f * trackHalfW_;
    float segLenD = 2.0f * trackHalfD_;
    float d = 0.0f;
    if (nz <= 0) {
        d = clampf(wp.x + trackHalfW_, 0.0f, segLenW);
    } else if (nx >= width_ + 1) {
        d = segLenW + clampf(wp.z + trackHalfD_, 0.0f, segLenD);
    } else if (nz >= depth_ + 1) {
        d = segLenW + segLenD + clampf(trackHalfW_ - wp.x, 0.0f, segLenW);
    } else {
        d = 2.0f * segLenW + segLenD + clampf(trackHalfD_ - wp.z, 0.0f, segLenD);
    }
    float t = d / std::max(1.0f, trackPerimeter_);
    return t - std::floor(t);
}

void GameSimulation::recomputeOutsideReachable() const {
    int nw = navW();
    int nd = navD();
    int total = nw * nd;
    std::fill_n(outsideReachable_.begin(), total, static_cast<uint8_t>(0));

    int qHead = 0;
    int qTail = 0;
    outsideReachable_[0] = 1;
    bfsQueue_[qTail++] = 0;

    const int dx[4] = {1, -1, 0, 0};
    const int dz[4] = {0, 0, 1, -1};
    while (qHead < qTail) {
        int cur = bfsQueue_[qHead++];
        int cx = cur % nw;
        int cz = cur / nw;
        for (int k = 0; k < 4; ++k) {
            int nx = cx + dx[k];
            int nz = cz + dz[k];
            if (!isNavWalkable(nx, nz)) continue;
            int nIdx = navIdx(nx, nz);
            if (outsideReachable_[nIdx] == 0) {
                outsideReachable_[nIdx] = 1;
                bfsQueue_[qTail++] = nIdx;
            }
        }
    }

    uint32_t mask = 0;
    for (int gz = 0; gz < depth_; ++gz) {
        int nz = gz + 1;
        for (int gx = 0; gx < width_; ++gx) {
            const VoxelCell& c = grid_[cellIdx(gx, gz)];
            if (c.height == 0 || c.isWall || c.colorId == 0 || c.colorId >= 32) continue;
            int nx = gx + 1;
            if (outsideReachable_[navIdx(nx + 1, nz)] != 0 ||
                outsideReachable_[navIdx(nx - 1, nz)] != 0 ||
                outsideReachable_[navIdx(nx, nz + 1)] != 0 ||
                outsideReachable_[navIdx(nx, nz - 1)] != 0) {
                mask |= (1u << c.colorId);
            }
        }
    }
    exposedColorMask_ = mask;
    reachabilityDirty_ = false;
}

void GameSimulation::resetUnitKeepCapacity(AxolotlUnit& u) {
    u.state = UnitState::INACTIVE;
    u.colorId = 1;
    u.remainingBites = 0;
    u.maxBites = 0;
    u.trackT = 0.0f;
    u.lapDistance = 0.0f;
    u.worldX = 0.0f;
    u.worldY = 0.0f;
    u.worldZ = 0.0f;
    u.facingYaw = 0.0f;
    u.gillPhase = 0.0f;
    u.tailPhase = 0.0f;
    u.chewPulse = 0.0f;
    u.biteCooldown = 0.0f;
    u.dockSlot = -1;
    u.launchProgress = 0.0f;
    u.launchStartX = 0.0f;
    u.launchStartY = 0.0f;
    u.launchStartZ = 0.0f;
    u.holeDiveLeaping = false;
    u.diveLeapT = 0.0f;
    u.diveStartX = 0.0f;
    u.diveStartY = 0.0f;
    u.diveStartZ = 0.0f;
    u.navNx = 0;
    u.navNz = 0;
    u.pathIndex = 0;
    u.path.clear();
    u.huntTargetGx = -1;
    u.huntTargetGz = -1;
    u.hasHuntTarget = false;
    u.returningToDock = false;
    u.tongue = TongueState{};
}

void GameSimulation::releaseUnitClaim(int unitIdx) {
    AxolotlUnit& u = units_[unitIdx];
    if (u.hasHuntTarget && inBounds(u.huntTargetGx, u.huntTargetGz)) {
        VoxelCell& c = grid_[cellIdx(u.huntTargetGx, u.huntTargetGz)];
        if (c.claimedByUnit == static_cast<uint8_t>(unitIdx)) {
            c.claimedByUnit = 0xFF;
        }
    }
    u.hasHuntTarget = false;
    u.huntTargetGx = -1;
    u.huntTargetGz = -1;
}

void GameSimulation::spawnPodAt(int colIndex, int rowIndex, int assignedDockSlot, float entryJitterT) {
    int slot = allocateUnitSlot();
    if (slot < 0 || colIndex < 0 || colIndex >= colCount_) return;
    if (rowIndex < 0 || rowIndex >= static_cast<int>(queues_[colIndex].size())) return;

    PodDef pod = queues_[colIndex][rowIndex];
    queues_[colIndex].erase(queues_[colIndex].begin() + rowIndex);
    queueDirty_ = true;
    triggerQueueStepAnim(colIndex, rowIndex);

    Vec3 startPos = queuePodWorldPos(colIndex, rowIndex);
    int entryNx = 1;
    int entryNz = depth_ + 1;
    if (landscapeLayout_) {
        entryNx = 0;
        entryNz = clampVal(
            static_cast<int>(std::round(startPos.z + entryJitterT * 12.0f + depth_ * 0.5f + 0.5f)),
            1,
            depth_
        );
    } else {
        entryNx = clampVal(
            static_cast<int>(std::round(startPos.x + entryJitterT * 20.0f + width_ * 0.5f + 0.5f)),
            1,
            width_
        );
        entryNz = depth_ + 1;
    }
    Vec3 entryWorld = navToWorld(entryNx, entryNz);

    AxolotlUnit& u = units_[slot];
    resetUnitKeepCapacity(u);
    u.state = UnitState::LAUNCHING;
    u.colorId = pod.colorId;
    u.remainingBites = pod.bites;
    u.maxBites = pod.bites;
    u.dockSlot = assignedDockSlot;
    u.navNx = entryNx;
    u.navNz = entryNz;
    u.trackT = perimeterNavToTrackT(entryNx, entryNz);
    u.lapDistance = 0.0f;
    u.launchProgress = 0.0f;
    u.launchStartX = startPos.x;
    u.launchStartY = startPos.y;
    u.launchStartZ = startPos.z;
    u.worldX = startPos.x;
    u.worldY = startPos.y;
    u.worldZ = startPos.z;
    u.facingYaw = std::atan2(-(entryWorld.z - startPos.z), entryWorld.x - startPos.x);
    u.gillPhase = static_cast<float>(slot) * 1.1f;

    emitSound(SoundCue::POD_LAUNCH, 0, pod.colorId);
}

void GameSimulation::spawnPodFromColumn(int colIndex, int assignedDockSlot, float entryJitterT) {
    spawnPodAt(colIndex, 0, assignedDockSlot, entryJitterT);
}

bool GameSimulation::tapQueueColumn(int colIndex) {
    if (phase_ != GamePhase::PLAYING) return false;
    if (colIndex < 0 || colIndex >= colCount_ || queues_[colIndex].empty()) return false;

    const PodDef& front = queues_[colIndex].front();
    if (front.freezeCount > 0) return false;
    if (!isChainReady(colIndex)) return false;

    int partnerCol = -1;
    if (front.chainId > 0) {
        for (int c = 0; c < colCount_; ++c) {
            if (c != colIndex && !queues_[c].empty() && queues_[c][0].chainId == front.chainId) {
                if (queues_[c][0].freezeCount > 0) return false;
                partnerCol = c;
                break;
            }
        }
    }

    int neededSlots = (partnerCol >= 0) ? 2 : 1;
    if (activeSlotCount() + neededSlots > dockCapacity()) return false;

    int slotA = firstFreeDockSlot();
    if (slotA < 0) return false;

    spawnPodFromColumn(colIndex, slotA, 0.0f);
    if (partnerCol >= 0) {
        int slotB = firstFreeDockSlot();
        if (slotB >= 0) {
            spawnPodFromColumn(partnerCol, slotB, -0.05f);
        }
    }

    decrementFreezeCounters();
    revealFrontQuestionPods();
    ++pendingHaptics_;
    return true;
}

bool GameSimulation::hasExposedColor(uint8_t colorId) const {
    if (colorId == 0 || colorId >= 32) return false;
    if (reachabilityDirty_) {
        recomputeOutsideReachable();
    }
    return (exposedColorMask_ & (1u << colorId)) != 0u;
}

bool GameSimulation::findPathToNearestExposedTarget(int unitIdx) {
    AxolotlUnit& u = units_[unitIdx];
    releaseUnitClaim(unitIdx);
    u.path.clear();
    u.pathIndex = 0;
    if (u.remainingBites <= 0) return false;

    int startNx = clampVal(u.navNx, 0, width_ + 1);
    int startNz = clampVal(u.navNz, 0, depth_ + 1);
    if (!isNavWalkable(startNx, startNz)) {
        startNx = 0;
        startNz = depth_ + 1;
        u.navNx = startNx;
        u.navNz = startNz;
    }

    int nw = navW();
    int nd = navD();
    int total = nw * nd;
    std::fill_n(bfsParent_.begin(), total, -1);

    int startIdx = navIdx(startNx, startNz);
    bfsParent_[startIdx] = startIdx;

    int qHead = 0;
    int qTail = 0;
    bfsQueue_[qTail++] = startIdx;

    const int dx[4] = {0, 1, 0, -1};
    const int dz[4] = {-1, 0, 1, 0};

    int goalNavIdx = -1;
    int targetGx = -1;
    int targetGz = -1;

    while (qHead < qTail) {
        int cur = bfsQueue_[qHead++];
        int cx = cur % nw;
        int cz = cur / nw;

        // Check 4 cardinal neighbors for an unclaimed matching voxel
        for (int k = 0; k < 4; ++k) {
            int tx = cx + dx[k];
            int tz = cz + dz[k];
            int gx = tx - 1;
            int gz = tz - 1;
            if (inBounds(gx, gz)) {
                const VoxelCell& cell = grid_[cellIdx(gx, gz)];
                if (cell.height > 0 && !cell.isWall &&
                    cell.colorId == u.colorId && cell.claimedByUnit == 0xFF) {
                    goalNavIdx = cur;
                    targetGx = gx;
                    targetGz = gz;
                    break;
                }
            }
        }
        if (goalNavIdx >= 0) break;

        for (int k = 0; k < 4; ++k) {
            int nx = cx + dx[k];
            int nz = cz + dz[k];
            if (!isNavWalkable(nx, nz)) continue;
            int nIdx = navIdx(nx, nz);
            if (bfsParent_[nIdx] < 0) {
                bfsParent_[nIdx] = cur;
                bfsQueue_[qTail++] = nIdx;
            }
        }
    }

    if (goalNavIdx < 0) return false;

    u.path.clear();
    int cur = goalNavIdx;
    while (cur != startIdx) {
        u.path.push_back(NavCoord{static_cast<int16_t>(cur % nw), static_cast<int16_t>(cur / nw)});
        cur = bfsParent_[cur];
    }
    std::reverse(u.path.begin(), u.path.end());
    u.pathIndex = 0;

    grid_[cellIdx(targetGx, targetGz)].claimedByUnit = static_cast<uint8_t>(unitIdx);
    u.huntTargetGx = targetGx;
    u.huntTargetGz = targetGz;
    u.hasHuntTarget = true;
    u.returningToDock = false;
    return true;
}

bool GameSimulation::findPathToExitPerimeter(int unitIdx, bool preferSouthDock) {
    AxolotlUnit& u = units_[unitIdx];
    u.path.clear();
    u.pathIndex = 0;

    int startNx = clampVal(u.navNx, 0, width_ + 1);
    int startNz = clampVal(u.navNz, 0, depth_ + 1);
    if (!isNavWalkable(startNx, startNz)) {
        startNx = 0;
        startNz = depth_ + 1;
        u.navNx = startNx;
        u.navNz = startNz;
    }

    int targetSlot = (u.dockSlot >= 0) ? u.dockSlot : 0;
    Vec3 slotWorld = dockSlotWorldPos(targetSlot);
    int goalSouthNx = clampVal(static_cast<int>(std::round(slotWorld.x + width_ * 0.5f + 0.5f)), 1, width_);
    int goalSouthNz = depth_ + 1;

    if (preferSouthDock && startNx == goalSouthNx && startNz == goalSouthNz) return true;
    if (!preferSouthDock && isNavPerimeter(startNx, startNz)) return true;

    int nw = navW();
    int nd = navD();
    int total = nw * nd;
    std::fill_n(bfsParent_.begin(), total, -1);

    int startIdx = navIdx(startNx, startNz);
    bfsParent_[startIdx] = startIdx;

    int qHead = 0;
    int qTail = 0;
    bfsQueue_[qTail++] = startIdx;

    const int dx[4] = {0, 1, 0, -1};
    const int dz[4] = {-1, 0, 1, 0};

    int goalIdx = -1;
    while (qHead < qTail) {
        int cur = bfsQueue_[qHead++];
        int cx = cur % nw;
        int cz = cur / nw;
        if (preferSouthDock) {
            if (cx == goalSouthNx && cz == goalSouthNz) {
                goalIdx = cur;
                break;
            }
        } else {
            if (isNavPerimeter(cx, cz)) {
                goalIdx = cur;
                break;
            }
        }
        for (int k = 0; k < 4; ++k) {
            int nx = cx + dx[k];
            int nz = cz + dz[k];
            if (!isNavWalkable(nx, nz)) continue;
            int nIdx = navIdx(nx, nz);
            if (bfsParent_[nIdx] < 0) {
                bfsParent_[nIdx] = cur;
                bfsQueue_[qTail++] = nIdx;
            }
        }
    }

    if (goalIdx < 0) return false;
    int cur = goalIdx;
    while (cur != startIdx) {
        u.path.push_back(NavCoord{static_cast<int16_t>(cur % nw), static_cast<int16_t>(cur / nw)});
        cur = bfsParent_[cur];
    }
    std::reverse(u.path.begin(), u.path.end());
    u.pathIndex = 0;
    return true;
}

void GameSimulation::beginSnapAtTarget(int unitIdx) {
    AxolotlUnit& u = units_[unitIdx];
    if (!u.hasHuntTarget || !inBounds(u.huntTargetGx, u.huntTargetGz)) return;

    const VoxelCell& cell = grid_[cellIdx(u.huntTargetGx, u.huntTargetGz)];
    if (cell.height == 0 || cell.isWall || cell.colorId != u.colorId) {
        releaseUnitClaim(unitIdx);
        u.path.clear();
        u.pathIndex = 0;
        return;
    }

    float wx = static_cast<float>(u.huntTargetGx) - width_ * 0.5f + 0.5f;
    float wz = static_cast<float>(u.huntTargetGz) - depth_ * 0.5f + 0.5f;
    float wy = static_cast<float>(cell.height) - 0.5f;

    u.state = UnitState::SNAPPING;
    u.tongue.active = true;
    u.tongue.timer = 0.0f;
    u.tongue.duration = 0.075f;
    u.tongue.ateOnApex = false;
    u.tongue.targetX = u.huntTargetGx;
    u.tongue.targetZ = u.huntTargetGz;
    u.tongue.targetWorldX = wx;
    u.tongue.targetWorldY = wy;
    u.tongue.targetWorldZ = wz;
    int biteStep = std::max(1, u.maxBites - u.remainingBites + 1);
    emitSound(SoundCue::TONGUE_SNAP, biteStep, u.maxBites, u.colorId);
}

void GameSimulation::unlockAllWalls() {
    for (int z = 0; z < depth_; ++z) {
        for (int x = 0; x < width_; ++x) {
            VoxelCell& c = grid_[cellIdx(x, z)];
            if (c.isWall && c.height > 0) {
                c.isWall = false;
                c.height = 0;
                c.colorId = 0;
            }
        }
    }
    meshDirty_ = true;
    reachabilityDirty_ = true;
    emitSound(SoundCue::DOCK_WAKE);
}

void GameSimulation::popVoxelAt(int gx, int gz) {
    if (!inBounds(gx, gz)) return;
    VoxelCell& c = grid_[cellIdx(gx, gz)];
    if (c.height == 0 || c.isWall) return;

    uint8_t cid = c.colorId;
    bool hadKey = c.hasKey;
    c.height = 0;
    c.colorId = 0;
    c.hasKey = false;
    c.isMystery = false;
    c.claimedByUnit = 0xFF;
    aliveVoxels_ = std::max(0, aliveVoxels_ - 1);
    meshDirty_ = true;
    reachabilityDirty_ = true;

    // Reveal adjacent mystery pixels when neighbor pops
    const int dx[4] = {1, -1, 0, 0};
    const int dz[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k) {
        int nx = gx + dx[k], nz = gz + dz[k];
        if (inBounds(nx, nz)) {
            grid_[cellIdx(nx, nz)].isMystery = false;
        }
    }

    if (hadKey) {
        ++keysCollected_;
        if (totalKeys_ > 0 && keysCollected_ >= totalKeys_) {
            unlockAllWalls();
        }
    }

    spawnPoppingVoxel(gx, gz, cid);

    comboCount_ = std::min(12, comboCount_ + 1);
    comboResetTimer_ = 0.85f;
    emitSound(SoundCue::VOXEL_POP, comboCount_, cid);
}

void GameSimulation::wakeMatchingDockedUnits() {
    for (int i = 0; i < kMaxAxolotls; ++i) {
        AxolotlUnit& u = units_[i];
        if (u.state == UnitState::SWIMMING && u.returningToDock && u.remainingBites > 0) {
            if (hasExposedColor(u.colorId)) {
                u.returningToDock = false;
                u.path.clear();
                u.pathIndex = 0;
            }
            continue;
        }
        if (u.state != UnitState::DOCKED) continue;
        if (u.remainingBites <= 0) {
            releaseUnitClaim(i);
            u.dockSlot = -1;
            u.navNx = clampVal(static_cast<int>(std::round(u.worldX + width_ * 0.5f + 0.5f)), 1, width_);
            u.navNz = depth_ + 1;
            u.trackT = perimeterNavToTrackT(u.navNx, u.navNz);
            u.state = UnitState::DIVING_TO_HOLE;
            u.holeDiveLeaping = false;
            continue;
        }
        if (hasExposedColor(u.colorId)) {
            int entryNx = clampVal(static_cast<int>(std::round(u.worldX + width_ * 0.5f + 0.5f)), 1, width_);
            int entryNz = depth_ + 1;
            u.navNx = entryNx;
            u.navNz = entryNz;
            u.trackT = perimeterNavToTrackT(entryNx, entryNz);
            u.state = UnitState::LAUNCHING;
            u.launchProgress = 0.0f;
            u.launchStartX = u.worldX;
            u.launchStartY = u.worldY;
            u.launchStartZ = u.worldZ;
            u.lapDistance = 0.0f;
            u.path.clear();
            u.pathIndex = 0;
            u.hasHuntTarget = false;
            u.returningToDock = false;
            // Keep u.dockSlot reserved until bites reach 0 (MAX!) and axolotl dives into hole
            emitSound(SoundCue::DOCK_WAKE, 0, u.colorId);
        }
    }
}

void GameSimulation::reevaluateFailState() {
    if (aliveVoxels_ <= 0) {
        if (phase_ != GamePhase::STAGE_COMPLETE) {
            phase_ = GamePhase::STAGE_COMPLETE;
            emitSound(SoundCue::STAGE_WIN);
            ++pendingHaptics_;
        }
        return;
    }

    bool allQueuesEmpty = (totalQueuedPods() == 0);
    bool anyCanWake = false;
    for (const auto& u : units_) {
        if (u.state == UnitState::DOCKED && hasExposedColor(u.colorId)) {
            anyCanWake = true;
            break;
        }
    }

    bool noActiveMoving = (countActiveTrackUnits() == 0);
    bool slotsBlockedOrExhausted = (activeSlotCount() >= dockCapacity()) || allQueuesEmpty;
    bool stalled = noActiveMoving && !anyCanWake && slotsBlockedOrExhausted;

    if (stalled) {
        if (phase_ == GamePhase::PLAYING) {
            phase_ = GamePhase::REEF_JAM;
            emitSound(SoundCue::STAGE_JAM);
        }
    } else if (phase_ == GamePhase::REEF_JAM) {
        phase_ = GamePhase::PLAYING;
    }
}

void GameSimulation::evaluateWinOrJam() {
    bool allQueuesEmpty = (totalQueuedPods() == 0);

    bool anyUnitActive = false;
    for (const auto& u : units_) {
        if (u.state != UnitState::INACTIVE) {
            anyUnitActive = true;
            break;
        }
    }

    if (aliveVoxels_ <= 0 || (allQueuesEmpty && !anyUnitActive)) {
        if (phase_ != GamePhase::STAGE_COMPLETE) {
            phase_ = GamePhase::STAGE_COMPLETE;
            emitSound(SoundCue::STAGE_WIN);
            ++pendingHaptics_;
        }
        return;
    }

    reevaluateFailState();
}

void GameSimulation::step(float dt) {
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.05f);

    if (shuffleAnimTimer_ > 0.0f) {
        shuffleAnimTimer_ = std::max(0.0f, shuffleAnimTimer_ - dt);
    }
    if (slotPopAnimTimer_ > 0.0f) {
        slotPopAnimTimer_ = std::max(0.0f, slotPopAnimTimer_ - dt);
    }
    for (int c = 0; c < kMaxQueues; ++c) {
        if (queueStepTimers_[c] > 0.0f) {
            queueStepTimers_[c] = std::max(0.0f, queueStepTimers_[c] - dt);
        }
    }
    if (comboResetTimer_ > 0.0f) {
        comboResetTimer_ -= dt;
        if (comboResetTimer_ <= 0.0f) comboCount_ = 0;
    }

    for (auto& pv : poppingVoxels_) {
        if (!pv.active) continue;
        pv.age += dt;
        if (pv.age >= pv.duration) pv.active = false;
    }

    float dtDiveTrack = (kDiveSpeedWorld * dt) / std::max(1.0f, trackPerimeter_);
    bool wokeCheckNeeded = false;

    for (int i = 0; i < kMaxAxolotls; ++i) {
        AxolotlUnit& u = units_[i];
        if (u.state == UnitState::INACTIVE) continue;

        u.gillPhase += dt * 7.5f;
        u.tailPhase += dt * (u.state == UnitState::DIVING_TO_HOLE ? 14.0f : 9.0f);
        if (u.chewPulse > 0.0f) u.chewPulse = std::max(0.0f, u.chewPulse - dt * 4.5f);
        if (u.biteCooldown > 0.0f) u.biteCooldown = std::max(0.0f, u.biteCooldown - dt);

        if (u.state == UnitState::LAUNCHING) {
            u.launchProgress += dt * 4.5f;
            Vec3 entryPos = navToWorld(u.navNx, u.navNz);
            float ease = clampf(u.launchProgress, 0.0f, 1.0f);
            float smooth = ease * ease * (3.0f - 2.0f * ease);
            u.worldX = lerp(u.launchStartX, entryPos.x, smooth);
            u.worldZ = lerp(u.launchStartZ, entryPos.z, smooth);
            u.worldY = lerp(u.launchStartY, 0.35f, smooth) + std::sin(smooth * kPi) * 2.0f;
            if (u.launchProgress >= 1.0f) {
                u.state = UnitState::SWIMMING;
                u.worldX = entryPos.x;
                u.worldZ = entryPos.z;
                u.worldY = 0.35f;
                u.trackT = perimeterNavToTrackT(u.navNx, u.navNz);
            }
        } else if (u.state == UnitState::SWIMMING) {
            if (u.remainingBites <= 0) {
                releaseUnitClaim(i);
                u.dockSlot = -1;
                u.hasHuntTarget = false;
                u.returningToDock = false;
                u.path.clear();
                u.pathIndex = 0;
                u.state = UnitState::DIVING_TO_HOLE;
                u.holeDiveLeaping = false;
                continue;
            }

            if (u.hasHuntTarget) {
                if (!inBounds(u.huntTargetGx, u.huntTargetGz) ||
                    grid_[cellIdx(u.huntTargetGx, u.huntTargetGz)].height == 0 ||
                    grid_[cellIdx(u.huntTargetGx, u.huntTargetGz)].colorId != u.colorId) {
                    releaseUnitClaim(i);
                    u.path.clear();
                    u.pathIndex = 0;
                }
            }

            if (!u.hasHuntTarget && !u.returningToDock) {
                if (!findPathToNearestExposedTarget(i)) {
                    u.returningToDock = true;
                    findPathToExitPerimeter(i, true);
                }
            }

            float budget = kSwimSpeedWorld * dt;
            while (budget > 1e-4f && u.pathIndex < u.path.size()) {
                const NavCoord& wpNav = u.path[u.pathIndex];
                Vec3 wp = navToWorld(wpNav.nx, wpNav.nz);
                float dx = wp.x - u.worldX;
                float dz = wp.z - u.worldZ;
                float dist = std::sqrt(dx * dx + dz * dz);
                if (dist > 1e-4f) {
                    float desiredYaw = std::atan2(-dz, dx);
                    u.facingYaw += wrapAngleDiff(u.facingYaw, desiredYaw) * std::min(1.0f, dt * 4.5f);
                }
                if (dist <= budget) {
                    u.worldX = wp.x;
                    u.worldZ = wp.z;
                    u.navNx = wpNav.nx;
                    u.navNz = wpNav.nz;
                    if (isNavPerimeter(u.navNx, u.navNz)) {
                        u.trackT = perimeterNavToTrackT(u.navNx, u.navNz);
                    }
                    ++u.pathIndex;
                    budget -= dist;
                } else {
                    float inv = budget / dist;
                    u.worldX += dx * inv;
                    u.worldZ += dz * inv;
                    budget = 0.0f;
                }
            }
            u.worldY = 0.35f + std::sin(u.gillPhase * 0.5f) * 0.08f;

            if (u.pathIndex >= u.path.size()) {
                if (u.hasHuntTarget) {
                    if (u.biteCooldown <= 0.0f) {
                        beginSnapAtTarget(i);
                    }
                } else if (u.returningToDock) {
                    if (hasExposedColor(u.colorId)) {
                        u.returningToDock = false;
                        u.path.clear();
                        u.pathIndex = 0;
                    } else {
                        if (u.dockSlot < 0) u.dockSlot = firstFreeDockSlot();
                        if (u.dockSlot >= 0) {
                            u.state = UnitState::DOCKED;
                            u.returningToDock = false;
                            u.path.clear();
                            u.pathIndex = 0;
                            emitSound(SoundCue::DOCK_PARK, 0, u.colorId);
                        } else {
                            u.returningToDock = false;
                        }
                    }
                }
            }
        } else if (u.state == UnitState::SNAPPING) {
            float desiredYaw = std::atan2(-(u.tongue.targetWorldZ - u.worldZ), u.tongue.targetWorldX - u.worldX);
            u.facingYaw += wrapAngleDiff(u.facingYaw, desiredYaw) * std::min(1.0f, dt * 5.0f);
            u.tongue.timer += dt;
            float p = clampf(u.tongue.timer / u.tongue.duration, 0.0f, 1.0f);
            if (!u.tongue.ateOnApex && p >= 0.45f) {
                u.tongue.ateOnApex = true;
                popVoxelAt(u.tongue.targetX, u.tongue.targetZ);
                u.remainingBites = std::max(0, u.remainingBites - 1);
                int biteStep = std::max(1, u.maxBites - u.remainingBites);
                emitSound(SoundCue::VOXEL_POP, biteStep, u.maxBites, u.colorId);
                u.hasHuntTarget = false;
                u.huntTargetGx = -1;
                u.huntTargetGz = -1;
                u.chewPulse = 1.0f;
                wokeCheckNeeded = true;
            }
            if (p >= 1.0f) {
                u.tongue.active = false;
                u.biteCooldown = 0.01f;
                u.path.clear();
                u.pathIndex = 0;
                if (u.remainingBites <= 0) {
                    u.dockSlot = -1;
                    u.state = UnitState::DIVING_TO_HOLE;
                    u.holeDiveLeaping = false;
                } else {
                    u.state = UnitState::SWIMMING;
                }
            }
        } else if (u.state == UnitState::DOCKED) {
            Vec3 slotPos = dockSlotWorldPos(u.dockSlot);
            u.worldX = lerp(u.worldX, slotPos.x, std::min(1.0f, dt * 12.0f));
            u.worldZ = lerp(u.worldZ, slotPos.z, std::min(1.0f, dt * 12.0f));
            u.worldY = lerp(u.worldY, slotPos.y + std::sin(u.gillPhase * 0.4f) * 0.03f, std::min(1.0f, dt * 12.0f));
            u.facingYaw += wrapAngleDiff(u.facingYaw, kPi * 0.5f) * std::min(1.0f, dt * 10.0f);
        } else if (u.state == UnitState::DIVING_TO_HOLE) {
            if (!u.holeDiveLeaping && !isNavPerimeter(u.navNx, u.navNz)) {
                if (u.path.empty()) {
                    findPathToExitPerimeter(i, false);
                }
                float budget = kDiveSpeedWorld * dt;
                while (budget > 1e-4f && u.pathIndex < u.path.size()) {
                    const NavCoord& wpNav = u.path[u.pathIndex];
                    Vec3 wp = navToWorld(wpNav.nx, wpNav.nz);
                    float dx = wp.x - u.worldX;
                    float dz = wp.z - u.worldZ;
                    float dist = std::sqrt(dx * dx + dz * dz);
                    if (dist > 1e-4f) {
                        float desiredYaw = std::atan2(-dz, dx);
                        u.facingYaw += wrapAngleDiff(u.facingYaw, desiredYaw) * std::min(1.0f, dt * 18.0f);
                    }
                    if (dist <= budget) {
                        u.worldX = wp.x;
                        u.worldZ = wp.z;
                        u.navNx = wpNav.nx;
                        u.navNz = wpNav.nz;
                        ++u.pathIndex;
                        budget -= dist;
                    } else {
                        float inv = budget / dist;
                        u.worldX += dx * inv;
                        u.worldZ += dz * inv;
                        budget = 0.0f;
                    }
                }
                u.worldY = 0.35f;
                if (isNavPerimeter(u.navNx, u.navNz) || u.pathIndex >= u.path.size()) {
                    u.trackT = perimeterNavToTrackT(u.navNx, u.navNz);
                    u.path.clear();
                    u.pathIndex = 0;
                }
            } else if (!u.holeDiveLeaping) {
                float diff = holeArcT_ - u.trackT;
                if (diff > 0.5f) diff -= 1.0f;
                if (diff < -0.5f) diff += 1.0f;

                if (std::fabs(diff) <= dtDiveTrack * 1.4f) {
                    u.trackT = holeArcT_;
                    u.holeDiveLeaping = true;
                    u.diveLeapT = 0.0f;
                    u.diveStartX = u.worldX;
                    u.diveStartY = u.worldY;
                    u.diveStartZ = u.worldZ;
                    u.facingYaw = std::atan2(-(holeWorldZ_ - u.worldZ), holeWorldX_ - u.worldX);
                } else {
                    float dir = diff >= 0.0f ? 1.0f : -1.0f;
                    u.trackT += dir * dtDiveTrack;
                    if (u.trackT >= 1.0f) u.trackT -= 1.0f;
                    if (u.trackT < 0.0f) u.trackT += 1.0f;
                    float tx = 0.0f, tz = 0.0f, tyaw = 0.0f;
                    evaluateTrackPosition(u.trackT, tx, tz, tyaw);
                    if (dir < 0.0f) tyaw += kPi;
                    u.worldX = tx;
                    u.worldZ = tz;
                    u.worldY = 0.35f;
                    u.facingYaw += wrapAngleDiff(u.facingYaw, tyaw) * std::min(1.0f, dt * 18.0f);
                }
            } else {
                u.diveLeapT += dt * 3.1f;
                float s = clampf(u.diveLeapT, 0.0f, 1.0f);
                u.worldX = lerp(u.diveStartX, holeWorldX_, s);
                u.worldZ = lerp(u.diveStartZ, holeWorldZ_, s);
                u.worldY = lerp(u.diveStartY, -1.6f, s * s) + 4.0f * 2.1f * s * (1.0f - s);
                if (s >= 1.0f) {
                    emitSound(SoundCue::HOLE_DIVE_SPLASH, 0, u.colorId);
                    u.state = UnitState::INACTIVE;
                    wokeCheckNeeded = true;
                }
            }
        }
    }

    if (wokeCheckNeeded) {
        wakeMatchingDockedUnits();
    }
    evaluateWinOrJam();
}

void GameSimulation::spawnPoppingVoxel(int gx, int gz, uint8_t colorId) {
    for (auto& pv : poppingVoxels_) {
        if (!pv.active) {
            pv.active = true;
            pv.x = static_cast<float>(gx) - width_ * 0.5f + 0.5f;
            pv.y = 0.5f;
            pv.z = static_cast<float>(gz) - depth_ * 0.5f + 0.5f;
            pv.age = 0.0f;
            pv.duration = 0.20f;
            pv.colorId = colorId;
            return;
        }
    }
}

void GameSimulation::emitSound(SoundCue cue, int step, int maxBites, uint8_t colorId) {
    soundEvents_.push_back(SoundEvent{cue, step, maxBites, colorId});
}

std::vector<SoundEvent> GameSimulation::drainSoundEvents() {
    auto out = std::move(soundEvents_);
    soundEvents_.clear();
    return out;
}

void GameSimulation::drainSoundEvents(std::vector<SoundEvent>& out) {
    out.clear();
    if (!soundEvents_.empty()) {
        out.swap(soundEvents_);
    }
}

int GameSimulation::drainHapticTicks() {
    int count = pendingHaptics_;
    pendingHaptics_ = 0;
    return count;
}

void GameSimulation::setVoxelHalfXZ(float halfXZ) {
    float clamped = clampf(halfXZ, 0.415f, 0.455f);
    if (std::fabs(clamped - voxelHalfXZ_) > 0.001f) {
        voxelHalfXZ_ = clamped;
        meshDirty_ = true;
    }
}

bool GameSimulation::rebuildVoxelMeshIfDirty(std::vector<float>& outVertices, std::vector<int16_t>& outIndices) {
    if (!meshDirty_) return false;
    meshDirty_ = false;

    outVertices.clear();
    outIndices.clear();
    const size_t estQuads = static_cast<size_t>(std::max(64, aliveVoxels_)) * 4u;
    if (outVertices.capacity() < estQuads * 4u * kFloatsPerVertex) {
        outVertices.reserve(std::min<size_t>(estQuads * 4u, 65000u) * kFloatsPerVertex);
        outIndices.reserve(std::min<size_t>(estQuads * 6u, 98000u));
    }

    auto isOccupied = [&](int x, int y, int z) -> bool {
        if (x < 0 || x >= width_ || z < 0 || z >= depth_ || y < 0) return false;
        return grid_[cellIdx(x, z)].height > y;
    };

    auto pushQuad = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3,
                        const Vec3& n, float r, float g, float b, float ao0, float ao1, float ao2, float ao3) {
        if (outVertices.size() / kFloatsPerVertex + 4 > 65000) return;
        uint16_t baseU = static_cast<uint16_t>(outVertices.size() / kFloatsPerVertex);
        int16_t base = static_cast<int16_t>(baseU);
        auto emitVert = [&](const Vec3& p, float ao) {
            outVertices.push_back(p.x);
            outVertices.push_back(p.y);
            outVertices.push_back(p.z);
            outVertices.push_back(n.x);
            outVertices.push_back(n.y);
            outVertices.push_back(n.z);
            outVertices.push_back(packAbgrFloat(r * ao, g * ao, b * ao));
        };
        emitVert(p0, ao0);
        emitVert(p1, ao1);
        emitVert(p2, ao2);
        emitVert(p3, ao3);

        outIndices.push_back(base);
        outIndices.push_back(base + 1);
        outIndices.push_back(base + 2);
        outIndices.push_back(base);
        outIndices.push_back(base + 2);
        outIndices.push_back(base + 3);
    };

    const float halfXZ = voxelHalfXZ_;
    const float halfY = 0.455f;

    for (int gz = 0; gz < depth_; ++gz) {
        for (int gx = 0; gx < width_; ++gx) {
            const VoxelCell& cell = grid_[cellIdx(gx, gz)];
            if (cell.height == 0 || cell.colorId == 0) continue;

            float cr = 0.5f, cg = 0.5f, cb = 0.5f;
            float hr = 0.55f, hg = 0.55f, hb = 0.55f;
            float sr = 0.42f, sg = 0.42f, sb = 0.45f;
            if (cell.isWall) {
                cr = 0.42f; cg = 0.46f; cb = 0.58f;
                hr = 0.52f; hg = 0.56f; hb = 0.68f;
                sr = 0.30f; sg = 0.33f; sb = 0.44f;
            } else if (cell.hasKey) {
                cr = 1.00f; cg = 0.85f; cb = 0.24f;
                hr = 1.00f; hg = 0.94f; hb = 0.52f;
                sr = 0.84f; sg = 0.66f; sb = 0.14f;
            } else if (cell.isMystery) {
                cr = 0.58f; cg = 0.54f; cb = 0.80f;
                hr = 0.68f; hg = 0.64f; hb = 0.90f;
                sr = 0.44f; sg = 0.40f; sb = 0.66f;
            } else {
                const PaletteColor& pal = palette_[std::min<int>(cell.colorId, kPaletteSize - 1)];
                cr = pal.r; cg = pal.g; cb = pal.b;
                hr = pal.hr; hg = pal.hg; hb = pal.hb;
                sr = pal.sr; sg = pal.sg; sb = pal.sb;
            }

            float cx = static_cast<float>(gx) - width_ * 0.5f + 0.5f;
            float cz = static_cast<float>(gz) - depth_ * 0.5f + 0.5f;

            for (int ly = 0; ly < cell.height; ++ly) {
                float cy = static_cast<float>(ly) + 0.48f;
                float x0 = cx - halfXZ, x1 = cx + halfXZ;
                float y0 = cy - halfY, y1 = cy + halfY;
                float z0 = cz - halfXZ, z1 = cz + halfXZ;

                if (!isOccupied(gx, ly + 1, gz)) {
                    pushQuad({x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0},
                             {0, 1, 0}, cr, cg, cb, 1.0f, 1.0f, 1.0f, 1.0f);
                }
                if (!isOccupied(gx, ly, gz + 1)) {
                    pushQuad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1},
                             {0, 0, 1}, sr, sg, sb, 0.92f, 0.92f, 1.0f, 1.0f);
                }
                if (!isOccupied(gx, ly, gz - 1)) {
                    pushQuad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0},
                             {0, 0, -1}, sr * 0.92f, sg * 0.92f, sb * 0.95f, 0.90f, 0.90f, 1.0f, 1.0f);
                }
                if (!isOccupied(gx + 1, ly, gz)) {
                    pushQuad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1},
                             {1, 0, 0}, hr * 0.88f, hg * 0.88f, hb * 0.90f, 0.92f, 0.92f, 1.0f, 1.0f);
                }
                if (!isOccupied(gx - 1, ly, gz)) {
                    pushQuad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0},
                             {-1, 0, 0}, sr * 0.92f, sg * 0.92f, sb * 0.95f, 0.90f, 0.90f, 1.0f, 1.0f);
                }
            }
        }
    }
    return true;
}

}  // namespace axolotl
