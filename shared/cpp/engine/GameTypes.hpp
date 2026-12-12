#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace axolotl {

static constexpr int kMaxGridW = 40;
static constexpr int kMaxGridD = 55;
static constexpr int kMaxCells = kMaxGridW * kMaxGridD;
static constexpr int kMaxDockSlots = 8;   // 5 base + up to 3 Add Tray boosters
static constexpr int kBaseDockSlots = 5;
static constexpr int kMaxQueues = 5;
static constexpr int kMaxAxolotls = 32;
static constexpr int kMaxParticles = 512;
static constexpr int kMaxRipples = 32;
static constexpr int kPaletteSize = 28;   // 0 = empty, 1..27 = deterministic palette IDs

struct PowerUpCharges {
    int addTray = 2;
    int hand = 2;
    int shuffle = 2;
    int superShooter = 2;
};

struct PaletteColor {
    uint8_t id = 0;
    float r = 1.0f, g = 1.0f, b = 1.0f;
    float hr = 1.0f, hg = 1.0f, hb = 1.0f;   // Highlight / top bevel
    float sr = 0.8f, sg = 0.8f, sb = 0.8f;   // Shadow / side bevel
    float er = 0.0f, eg = 0.0f, eb = 0.0f;   // Subtle emissive lift
    std::string name;
};

struct HoleDef {
    int side = 0;   // 0=North, 1=East, 2=South, 3=West
    float t = 0.5f; // Normalized perimeter arc position [0, 1)
};

struct PodDef {
    uint8_t colorId = 1;
    int bites = 1;
    bool isQuestion = false;
    int freezeCount = 0;
    int chainId = 0;
};

struct ManifestEntry {
    int id = 1;
    int sourceId = 1001;
    int width = 40;
    int depth = 55;
    std::string grade = "low";
    bool special = false;
};

struct LevelDef {
    int id = 1;
    int sourceId = 1001;
    std::string title;
    std::string grade = "low";
    int width = 40;
    int depth = 55;
    int colCount = 5;
    int rowCount = 11;
    int totalEatableVoxels = 0;
    int totalKeys = 0;
    bool usedFallbackColor = false;
    HoleDef hole;
    std::vector<int> uniqueColorIds;
    std::vector<std::vector<PodDef>> queues;
    std::vector<int8_t> picColors;      // -1 empty, 1..27 color
    std::vector<uint8_t> wallMask;      // 1 = wall obstacle
    std::vector<uint8_t> keyMask;       // 1 = key voxel
    std::vector<uint8_t> questionMask;  // 1 = mystery pixel
};

enum class UnitState : uint8_t {
    INACTIVE = 0,
    LAUNCHING,
    SWIMMING,
    SNAPPING,
    DOCKED,
    DIVING_TO_HOLE
};

enum class GamePhase : uint8_t {
    PLAYING = 0,
    STAGE_COMPLETE,
    REEF_JAM
};

enum class SoundCue : uint8_t {
    NONE = 0,
    POD_LAUNCH,
    TONGUE_SNAP,
    VOXEL_POP,
    DOCK_PARK,
    DOCK_WAKE,
    HOLE_DIVE_SPLASH,
    STAGE_WIN,
    STAGE_JAM,
    UI_CLICK,
    BOOSTER_TRIGGER
};

struct SoundEvent {
    SoundCue cue = SoundCue::NONE;
    int comboStep = 0;
    int maxBites = 1;
    uint8_t colorId = 0;
};

struct VoxelCell {
    uint8_t colorId = 0;
    uint8_t height = 0;
    uint8_t claimedByUnit = 0xFF;
    bool isWall = false;
    bool hasKey = false;
    bool isMystery = false;
};

struct TongueState {
    bool active = false;
    float timer = 0.0f;
    float duration = 0.10f;
    bool ateOnApex = false;
    int targetX = -1;
    int targetZ = -1;
    float targetWorldX = 0.0f;
    float targetWorldY = 0.0f;
    float targetWorldZ = 0.0f;
};

struct NavCoord {
    int16_t nx = 0;
    int16_t nz = 0;
};

struct AxolotlUnit {
    UnitState state = UnitState::INACTIVE;
    uint8_t colorId = 1;
    int remainingBites = 0;
    int maxBites = 0;

    float trackT = 0.0f;
    float lapDistance = 0.0f;
    float worldX = 0.0f;
    float worldY = 0.0f;
    float worldZ = 0.0f;
    float facingYaw = 0.0f;

    float gillPhase = 0.0f;
    float tailPhase = 0.0f;
    float chewPulse = 0.0f;
    float biteCooldown = 0.0f;

    int dockSlot = -1;
    float launchProgress = 0.0f;
    float launchStartX = 0.0f;
    float launchStartY = 0.0f;
    float launchStartZ = 0.0f;

    bool holeDiveLeaping = false;
    float diveLeapT = 0.0f;
    float diveStartX = 0.0f;
    float diveStartY = 0.0f;
    float diveStartZ = 0.0f;

    int navNx = 0;
    int navNz = 0;
    size_t pathIndex = 0;
    std::vector<NavCoord> path;
    int huntTargetGx = -1;
    int huntTargetGz = -1;
    bool hasHuntTarget = false;
    bool returningToDock = false;

    TongueState tongue;
};

struct Particle {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    float life = 0.0f;
    float maxLife = 0.45f;
    float size = 0.25f;
    uint8_t colorId = 1;
};

struct WaterRipple {
    bool active = false;
    float x = 0.0f;
    float z = 0.0f;
    float age = 0.0f;
    float maxAge = 0.85f;
    float maxRadius = 2.6f;
};

}  // namespace axolotl
