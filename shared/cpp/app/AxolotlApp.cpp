#include "AxolotlApp.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace axolotl {
namespace {

const char* kColorSymbols[kPaletteSize] = {
    "", "A", "B", "C", "D", "E", "F", "G", "H", "J",
    "K", "L", "M", "N", "P", "Q", "R", "S", "T", "U",
    "V", "W", "X", "Y", "Z", "#", "@", "*"
};

const Color4 kColWhite(1.0f, 1.0f, 1.0f, 1.0f);
const Color4 kColSubText(0.78f, 0.90f, 1.0f, 1.0f);
const Color4 kColBalancedTint(0.74f, 0.95f, 1.0f, 1.0f);
const Color4 kColFastTint(0.72f, 1.0f, 0.78f, 1.0f);
const Color4 kColBalancedText(0.75f, 0.96f, 1.0f, 1.0f);
const Color4 kColFastText(1.0f, 0.92f, 0.45f, 1.0f);
const Color4 kColFpsOnTint(0.74f, 1.0f, 0.86f, 1.0f);
const Color4 kColFpsOnText(0.45f, 1.0f, 0.65f, 1.0f);
const Color4 kColFpsOffText(0.76f, 0.82f, 0.94f, 1.0f);
const Color4 kColTrackUnlocked(0.32f, 0.78f, 1.0f, 0.95f);
const Color4 kColTrackLocked(0.24f, 0.30f, 0.56f, 0.75f);
const Color4 kColTrackBorder(0.11f, 0.16f, 0.38f, 0.95f);
const Color4 kColSelGlow(1.0f, 0.88f, 0.32f, 0.96f);
const Color4 kColNodeSel(1.0f, 0.98f, 0.84f, 1.0f);
const Color4 kColNodeComp(0.84f, 1.0f, 0.90f, 1.0f);
const Color4 kColNodeLock(0.45f, 0.50f, 0.72f, 0.78f);
const Color4 kColNodeLockText(0.68f, 0.74f, 0.88f, 0.8f);
const Color4 kColStarLock(0.65f, 0.70f, 0.85f, 0.75f);
const Color4 kColTagGold(1.0f, 0.92f, 0.36f, 1.0f);
const Color4 kColHomeFooter(0.86f, 0.94f, 1.0f, 0.95f);
const Color4 kColPlayTint(0.56f, 1.0f, 0.66f, 1.0f);
const Color4 kColHudFooter(0.72f, 0.90f, 1.0f, 0.96f);
const Color4 kColSpeedOn(0.82f, 1.0f, 0.88f, 1.0f);
const Color4 kColCbOn(0.75f, 1.0f, 0.85f, 1.0f);
const Color4 kColBarFill(0.28f, 0.90f, 0.52f, 1.0f);
const Color4 kColSlotWarn(1.0f, 0.45f, 0.45f, 1.0f);
const Color4 kColUnitMax(1.0f, 0.90f, 0.28f, 1.0f);
const Color4 kColHandTint(0.88f, 0.96f, 1.0f, 1.0f);
const Color4 kColShufTint(1.0f, 0.84f, 0.58f, 1.0f);
const Color4 kColBlastTint(1.0f, 0.74f, 0.96f, 1.0f);
const Color4 kColBannerBg(0.16f, 0.22f, 0.48f, 0.94f);
const Color4 kColBannerText(1.0f, 0.94f, 0.48f, 1.0f);
const Color4 kColModalScrim(0.04f, 0.06f, 0.16f, 0.65f);
const Color4 kColFailBody(0.92f, 0.95f, 1.0f, 1.0f);
const Color4 kColRetryTint(1.0f, 0.58f, 0.58f, 1.0f);
const Color4 kColBoosterActive(1.0f, 0.90f, 0.38f, 1.0f);
const Color4 kColBoosterDisabled(0.42f, 0.48f, 0.64f, 0.65f);
const Color4 kColBoosterActiveText(0.14f, 0.16f, 0.28f, 1.0f);
const Color4 kColBoosterDisText(0.75f, 0.80f, 0.90f, 0.75f);

const char* gpuQualityPrefName(GpuQuality q) {
    switch (q) {
        case GpuQuality::HIGH: return "HIGH";
        case GpuQuality::BALANCED: return "BALANCED";
        case GpuQuality::FAST: return "FAST";
    }
    return "HIGH";
}

bool parseGpuQuality(const std::string& s, GpuQuality& outQ) {
    if (s == "HIGH") { outQ = GpuQuality::HIGH; return true; }
    if (s == "BALANCED") { outQ = GpuQuality::BALANCED; return true; }
    if (s == "FAST") { outQ = GpuQuality::FAST; return true; }
    return false;
}

}  // namespace

AxolotlApp::AxolotlApp(PlatformBridge& bridge) : bridge_(bridge) {}

AxolotlApp::~AxolotlApp() {
    shutdown();
}

bool AxolotlApp::init(int screenW, int screenH) {
    if (initialized_) return true;
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);

    colorblindMode_ = bridge_.getPrefBool("colorblind", false);
    speedMultiplier_ = bridge_.getPrefBool("fast_speed", false) ? 2.0f : 1.0f;
    showFps_ = bridge_.getPrefBool("show_fps", false);

    std::vector<uint8_t> manifestBytes;
    if (bridge_.readAsset("levels/manifest.json", manifestBytes)) {
        std::string manifestJson(manifestBytes.begin(), manifestBytes.end());
        std::vector<ManifestEntry> entries;
        if (LevelLoader::parseManifestFromJson(manifestJson, entries)) {
            totalStages_ = std::max(1, static_cast<int>(entries.size()));
            sim_.setManifest(std::move(entries));
        }
    }

    PowerUpCharges charges;
    charges.addTray = bridge_.getPrefInt("chg_add_tray", 2);
    charges.hand = bridge_.getPrefInt("chg_hand", 2);
    charges.shuffle = bridge_.getPrefInt("chg_shuffle", 2);
    charges.superShooter = bridge_.getPrefInt("chg_blast", 2);
    sim_.setPowerUpCharges(charges);

    loadProgression();
    loadStage(selectedHomeLevel_);

    std::string savedQuality = bridge_.getPrefString("gpu_quality", "");
    if (!parseGpuQuality(savedQuality, gpuQuality_)) {
        gpuQuality_ = detectDefaultGpuQuality();
        bridge_.setPrefString("gpu_quality", gpuQualityPrefName(gpuQuality_));
    }

    if (!renderer_.init(gpuQuality_)) {
        bridge_.logInfo("Failed to initialize Renderer3D");
        return false;
    }

    std::vector<uint8_t> uiPng, fontPng;
    if (!bridge_.readAsset("ui/ui_atlas.png", uiPng) ||
        !bridge_.readAsset("ui/font_atlas.png", fontPng)) {
        bridge_.logInfo("Failed to read UI/Font PNG atlases");
        return false;
    }
    if (!batch2D_.init(uiPng.data(), uiPng.size(), fontPng.data(), fontPng.size())) {
        bridge_.logInfo("Failed to initialize SpriteBatch2D");
        return false;
    }

    audio_.init(bridge_);
    audio_.setEnabled(bridge_.getPrefBool("sound_enabled", true));

    updateSimulationTickRate();
    layoutButtons(screenW_, screenH_);
    renderer_.updateCameraFraming(sim_.boardWidth(), sim_.boardDepth(), screenW_, screenH_);
    scrollHomeToLevel(selectedHomeLevel_);

    initialized_ = true;
    return true;
}

void AxolotlApp::shutdown() {
    if (!initialized_) return;
    batch2D_.shutdown();
    renderer_.shutdown();
    initialized_ = false;
}

void AxolotlApp::resize(int screenW, int screenH) {
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);
    if (!initialized_) return;
    updateSimulationTickRate();
    layoutButtons(screenW_, screenH_);
    renderer_.updateCameraFraming(sim_.boardWidth(), sim_.boardDepth(), screenW_, screenH_);
    scrollHomeToLevel(selectedHomeLevel_);
}

void AxolotlApp::onPause() {
    saveProgression();
}

void AxolotlApp::onResume() {
    updateSimulationTickRate();
}

void AxolotlApp::renderAudioFrames(int16_t* outStereoInterleaved, int frameCount) {
    audio_.renderStereoFrames(outStereoInterleaved, frameCount);
}

void AxolotlApp::loadProgression() {
    highestUnlockedLevel_ = clampVal(bridge_.getPrefInt("highest_unlocked_level", 1), 1, totalStages_);
    std::string saved = bridge_.getPrefString("completed_levels", "");
    completedLevels_.clear();
    std::stringstream ss(saved);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        int id = 0;
        if (std::sscanf(tok.c_str(), "%d", &id) == 1 && id >= 1 && id <= totalStages_) {
            completedLevels_.insert(id);
            if (id + 1 <= totalStages_) {
                highestUnlockedLevel_ = std::max(highestUnlockedLevel_, id + 1);
            }
        }
    }
    selectedHomeLevel_ = clampVal(bridge_.getPrefInt("current_stage_id", highestUnlockedLevel_), 1, highestUnlockedLevel_);
}

void AxolotlApp::saveProgression() {
    bridge_.setPrefInt("highest_unlocked_level", highestUnlockedLevel_);
    bridge_.setPrefInt("current_stage_id", selectedHomeLevel_);
    std::string csv;
    for (auto it = completedLevels_.begin(); it != completedLevels_.end(); ++it) {
        if (!csv.empty()) csv += ',';
        csv += std::to_string(*it);
    }
    bridge_.setPrefString("completed_levels", csv);
}

void AxolotlApp::saveCharges() {
    const PowerUpCharges& c = sim_.powerUpCharges();
    bridge_.setPrefInt("chg_add_tray", c.addTray);
    bridge_.setPrefInt("chg_hand", c.hand);
    bridge_.setPrefInt("chg_shuffle", c.shuffle);
    bridge_.setPrefInt("chg_blast", c.superShooter);
}

bool AxolotlApp::loadStage(int stageId) {
    int clamped = clampVal(stageId, 1, totalStages_);
    int packIdx = (clamped - 1) / 100;
    if (packIdx != cachedPackIdx_ || cachedPackJson_.empty()) {
        std::vector<uint8_t> packBytes;
        std::string path = "levels/pack_" + std::to_string(packIdx) + ".json";
        if (!bridge_.readAsset(path, packBytes)) return false;
        cachedPackJson_.assign(packBytes.begin(), packBytes.end());
        cachedPackIdx_ = packIdx;
    }
    LevelDef def;
    if (!LevelLoader::parseLevelFromPackJson(cachedPackJson_, clamped, def)) {
        return false;
    }
    if (!sim_.loadLevel(def)) return false;
    selectedHomeLevel_ = clamped;
    winRecordedForStage_ = -1;
    saveProgression();
    boosterMode_ = BoosterMode::NONE;
    selectedQueueCol_ = -1;
    selectionFlashTimer_ = 0.0f;
    slotFullWarnTimer_ = 0.0f;
    bridge_.logInfo(sim_.levelDiagnosticsSummary());
    return true;
}

void AxolotlApp::updateSimulationTickRate() {
    fixedStep_ = (bridge_.getDisplayRefreshHz() >= 85.0f) ? (1.0f / 120.0f) : (1.0f / 60.0f);
}

GpuQuality AxolotlApp::detectDefaultGpuQuality() {
    int tier = bridge_.getDeviceTierHint();
    const char* rawRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    std::string glRenderer;
    if (rawRenderer) {
        glRenderer = rawRenderer;
        for (size_t i = 0; i < glRenderer.size(); ++i) {
            glRenderer[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(glRenderer[i])));
        }
    }
    bool isLegacyLowEnd =
        glRenderer.find("mali-400") != std::string::npos ||
        glRenderer.find("mali-450") != std::string::npos ||
        glRenderer.find("adreno (tm) 2") != std::string::npos ||
        glRenderer.find("adreno 2") != std::string::npos ||
        glRenderer.find("adreno (tm) 30") != std::string::npos ||
        glRenderer.find("adreno 30") != std::string::npos ||
        glRenderer.find("sgx 5") != std::string::npos ||
        glRenderer.find("sgx5") != std::string::npos ||
        glRenderer.find("tegra 3") != std::string::npos ||
        glRenderer.find("tegra 2") != std::string::npos ||
        glRenderer.find("videocore") != std::string::npos ||
        glRenderer.find("gc1000") != std::string::npos ||
        glRenderer.find("vivante") != std::string::npos;
    if (isLegacyLowEnd) return GpuQuality::FAST;
    if (tier > 0 && tier < 21) return GpuQuality::BALANCED;
    return GpuQuality::HIGH;
}

float AxolotlApp::homeNodeSizePx(float w, float h) const {
    return std::min(w * 0.185f, h * 0.088f);
}

int AxolotlApp::homeMaxDisplayedLevel() const {
    return std::min(totalStages_, highestUnlockedLevel_ + 12);
}

void AxolotlApp::scrollHomeToLevel(int levelId) {
    float h = std::max(480.0f, static_cast<float>(screenH_));
    float step = homeNodeStepPx(h);
    int maxLv = homeMaxDisplayedLevel();
    float contentH = step * (static_cast<float>(maxLv) + 1.2f);
    homeMaxScrollY_ = std::max(0.0f, contentH - homePathArea_.h);
    float nodeOffsetFromBottom = step * (static_cast<float>(clampVal(levelId, 1, maxLv)) - 0.3f);
    homeScrollY_ = clampf(nodeOffsetFromBottom - homePathArea_.h * 0.48f, 0.0f, homeMaxScrollY_);
}

void AxolotlApp::layoutButtons(int w, int h) {
    float wf = static_cast<float>(w);
    float hf = static_cast<float>(h);
    float pad = wf * 0.024f;
    float topBtnH = hf * 0.052f;
    float sqSize = std::min(wf * 0.102f, topBtnH * 1.10f);
    float topY = hf - pad - topBtnH;

    // Home screen controls (top-left: GFX + FPS side-by-side; top-right: Sound)
    btnHomeGfx_.set(pad, hf - pad - sqSize, sqSize, sqSize);
    btnHomeFps_.set(pad * 1.45f + sqSize, hf - pad - sqSize, sqSize, sqSize);
    btnHomeSound_.set(wf - pad - sqSize, hf - pad - sqSize, sqSize, sqSize);

    float playW = wf * 0.68f;
    float playH = hf * 0.078f;
    btnHomePlay_.set((wf - playW) * 0.5f, pad * 1.4f, playW, playH);
    float pathTop = hf - pad * 2.0f - hf * 0.108f;
    float pathBot = btnHomePlay_.y + btnHomePlay_.h + pad * 1.4f;
    homePathArea_.set(wf * 0.04f, pathBot, wf * 0.92f, std::max(120.0f, pathTop - pathBot));

    // Gameplay top HUD
    btnHome_.set(pad, topY, sqSize, topBtnH);
    btnSpeed_.set(pad * 1.5f + sqSize, topY, wf * 0.135f, topBtnH);
    btnSound_.set(wf - pad - sqSize, topY, sqSize, topBtnH);
    btnColorblind_.set(wf - pad * 1.5f - sqSize - wf * 0.125f, topY, wf * 0.125f, topBtnH);

    // Bottom Power-Ups Dock
    float botH = hf * 0.066f;
    float botY = pad * 0.9f;
    float btnW = (wf - pad * 5.0f) / 4.0f;
    btnAddTray_.set(pad, botY, btnW, botH);
    btnHand_.set(pad * 2.0f + btnW, botY, btnW, botH);
    btnShuffle_.set(pad * 3.0f + btnW * 2.0f, botY, btnW, botH);
    btnSuperShooter_.set(pad * 4.0f + btnW * 3.0f, botY, btnW, botH);

    float modalW = wf * 0.66f;
    float modalX = (wf - modalW) * 0.5f;
    btnModalPrimary_.set(modalX, hf * 0.395f, modalW, hf * 0.072f);
    float secW = wf * 0.42f;
    btnModalSecondary_.set((wf - secW) * 0.5f, hf * 0.305f, secW, hf * 0.060f);
}

int AxolotlApp::detectButtonId(float x, float uiY) const {
    if (screenMode_ == ScreenMode::HOME) {
        if (btnHomePlay_.contains(x, uiY)) return 1;
        if (btnHomeSound_.contains(x, uiY)) return 2;
        if (btnHomeGfx_.contains(x, uiY)) return 7;
        if (btnHomeFps_.contains(x, uiY)) return 8;
        return 0;
    }
    if (sim_.isLevelWon() || (sim_.isLevelFailed() && boosterMode_ == BoosterMode::NONE)) {
        if (btnModalPrimary_.contains(x, uiY)) return 10;
        if (btnModalSecondary_.contains(x, uiY)) return 11;
        return 0;
    }
    if (btnHome_.contains(x, uiY)) return 3;
    if (btnSpeed_.contains(x, uiY)) return 4;
    if (btnColorblind_.contains(x, uiY)) return 5;
    if (btnSound_.contains(x, uiY)) return 6;
    if (btnAddTray_.contains(x, uiY)) return 20;
    if (btnHand_.contains(x, uiY)) return 21;
    if (btnShuffle_.contains(x, uiY)) return 22;
    if (btnSuperShooter_.contains(x, uiY)) return 23;
    return 0;
}

void AxolotlApp::onTouchDown(float screenXPx, float screenYPxTopDown) {
    float uiY = static_cast<float>(screenH_) - screenYPxTopDown;
    touchDownY_ = uiY;
    touchLastY_ = uiY;
    touchDragAccum_ = 0.0f;
    homeVelocityY_ = 0.0f;
    pressedButtonId_ = detectButtonId(screenXPx, uiY);
}

void AxolotlApp::onTouchDragged(float screenXPx, float screenYPxTopDown) {
    float uiY = static_cast<float>(screenH_) - screenYPxTopDown;
    float dy = uiY - touchLastY_;
    touchDragAccum_ += std::fabs(dy);
    touchLastY_ = uiY;

    if (screenMode_ == ScreenMode::HOME && homePathArea_.contains(screenXPx, uiY)) {
        homeScrollY_ = clampf(homeScrollY_ - dy, 0.0f, homeMaxScrollY_);
        homeVelocityY_ = (-dy / std::max(0.008f, lastFrameDt_)) * 0.35f;
    }
}

void AxolotlApp::onTouchUp(float screenXPx, float screenYPxTopDown) {
    float uiY = static_cast<float>(screenH_) - screenYPxTopDown;
    pressedButtonId_ = 0;
    if (touchDragAccum_ > static_cast<float>(screenH_) * 0.018f) {
        return;
    }
    if (screenMode_ == ScreenMode::HOME) {
        handleHomeTap(screenXPx, uiY);
    } else {
        handleGameplayTap(screenXPx, screenYPxTopDown, uiY);
    }
}

void AxolotlApp::handleHomeTap(float x, float uiY) {
    if (btnHomeGfx_.contains(x, uiY)) {
        gpuQuality_ = nextGpuQuality(gpuQuality_);
        bridge_.setPrefString("gpu_quality", gpuQualityPrefName(gpuQuality_));
        renderer_.setGpuQuality(gpuQuality_);
        audio_.playButton();
        bridge_.triggerHapticTick();
        return;
    }

    if (btnHomeFps_.contains(x, uiY)) {
        showFps_ = !showFps_;
        bridge_.setPrefBool("show_fps", showFps_);
        audio_.playButton();
        bridge_.triggerHapticTick();
        return;
    }

    if (btnHomeSound_.contains(x, uiY)) {
        bool next = !audio_.isEnabled();
        audio_.setEnabled(next);
        bridge_.setPrefBool("sound_enabled", next);
        audio_.playButton();
        bridge_.triggerHapticTick();
        return;
    }

    if (btnHomePlay_.contains(x, uiY)) {
        audio_.playButton();
        loadStage(selectedHomeLevel_);
        screenMode_ = ScreenMode::GAMEPLAY;
        bridge_.triggerHapticTick();
        return;
    }

    if (homePathArea_.contains(x, uiY)) {
        float w = static_cast<float>(screenW_);
        float h = static_cast<float>(screenH_);
        float step = homeNodeStepPx(h);
        float nodeSz = homeNodeSizePx(w, h);
        int maxLv = homeMaxDisplayedLevel();
        for (int lvl = 1; lvl <= maxLv; ++lvl) {
            float nx = homeNodeCenterX(lvl, homePathArea_);
            float ny = homeNodeCenterY(lvl, homePathArea_, step);
            if (ny < homePathArea_.y - nodeSz || ny > homePathArea_.y + homePathArea_.h + nodeSz) continue;
            float hitR = nodeSz * 0.62f;
            if (std::fabs(x - nx) <= hitR && std::fabs(uiY - ny) <= hitR) {
                if (lvl <= highestUnlockedLevel_) {
                    audio_.playButton();
                    selectedHomeLevel_ = lvl;
                    saveProgression();
                    bridge_.triggerHapticTick();
                }
                return;
            }
        }
    }
}

bool AxolotlApp::pickQueuePodAt(float wx, float wz, int cols, float startX, float spacingX, float frontZ,
                                int& outCol, int& outRow) const {
    int bestCol = -1;
    float bestDistX = spacingX * 0.52f;
    for (int c = 0; c < cols; ++c) {
        float d = std::fabs(wx - (startX + c * spacingX));
        if (d < bestDistX) {
            bestDistX = d;
            bestCol = c;
        }
    }
    if (bestCol < 0) return false;
    int visible = std::min<int>(static_cast<int>(sim_.queues()[bestCol].size()), 3);
    for (int r = 0; r < visible; ++r) {
        float rz = frontZ + static_cast<float>(r) * 5.6f;
        if (std::fabs(wz - rz) <= 2.7f) {
            outCol = bestCol;
            outRow = r;
            return true;
        }
    }
    return false;
}

void AxolotlApp::handleGameplayTap(float screenX, float screenYTopDown, float uiY) {
    if (sim_.isLevelWon()) {
        if (btnModalPrimary_.contains(screenX, uiY)) {
            audio_.playButton();
            int nextId = (sim_.currentLevelId() < totalStages_) ? (sim_.currentLevelId() + 1) : 1;
            loadStage(nextId);
            bridge_.triggerHapticTick();
        } else if (btnModalSecondary_.contains(screenX, uiY)) {
            audio_.playButton();
            selectedHomeLevel_ = highestUnlockedLevel_;
            saveProgression();
            scrollHomeToLevel(selectedHomeLevel_);
            screenMode_ = ScreenMode::HOME;
            bridge_.triggerHapticTick();
        }
        return;
    }

    if (btnAddTray_.contains(screenX, uiY)) {
        audio_.playButton();
        boosterMode_ = BoosterMode::NONE;
        if (sim_.useAddTray()) {
            saveCharges();
            bridge_.triggerHapticTick();
        }
        return;
    }
    if (btnHand_.contains(screenX, uiY)) {
        audio_.playButton();
        if (boosterMode_ == BoosterMode::HAND_SELECT) {
            boosterMode_ = BoosterMode::NONE;
        } else if (sim_.canUseHandPick()) {
            boosterMode_ = BoosterMode::HAND_SELECT;
            bridge_.triggerHapticTick();
        }
        return;
    }
    if (btnShuffle_.contains(screenX, uiY)) {
        audio_.playButton();
        boosterMode_ = BoosterMode::NONE;
        if (sim_.useShuffle()) {
            saveCharges();
            bridge_.triggerHapticTick();
        }
        return;
    }
    if (btnSuperShooter_.contains(screenX, uiY)) {
        audio_.playButton();
        if (boosterMode_ == BoosterMode::SUPER_SHOOTER_SELECT) {
            boosterMode_ = BoosterMode::NONE;
        } else if (sim_.canUseSuperShooter()) {
            boosterMode_ = BoosterMode::SUPER_SHOOTER_SELECT;
            bridge_.triggerHapticTick();
        }
        return;
    }

    if (sim_.isLevelFailed() && boosterMode_ == BoosterMode::NONE) {
        if (btnModalPrimary_.contains(screenX, uiY)) {
            audio_.playButton();
            sim_.restartLevel();
            boosterMode_ = BoosterMode::NONE;
            selectedQueueCol_ = -1;
            selectionFlashTimer_ = 0.0f;
            slotFullWarnTimer_ = 0.0f;
            bridge_.triggerHapticTick();
        } else if (btnModalSecondary_.contains(screenX, uiY)) {
            audio_.playButton();
            scrollHomeToLevel(selectedHomeLevel_);
            screenMode_ = ScreenMode::HOME;
            bridge_.triggerHapticTick();
        }
        return;
    }

    if (btnHome_.contains(screenX, uiY)) {
        audio_.playButton();
        boosterMode_ = BoosterMode::NONE;
        scrollHomeToLevel(selectedHomeLevel_);
        screenMode_ = ScreenMode::HOME;
        bridge_.triggerHapticTick();
        return;
    }
    if (btnSpeed_.contains(screenX, uiY)) {
        audio_.playButton();
        speedMultiplier_ = (speedMultiplier_ < 1.5f) ? 2.0f : 1.0f;
        bridge_.setPrefBool("fast_speed", speedMultiplier_ > 1.5f);
        bridge_.triggerHapticTick();
        return;
    }
    if (btnColorblind_.contains(screenX, uiY)) {
        audio_.playButton();
        colorblindMode_ = !colorblindMode_;
        bridge_.setPrefBool("colorblind", colorblindMode_);
        return;
    }
    if (btnSound_.contains(screenX, uiY)) {
        bool next = !audio_.isEnabled();
        audio_.setEnabled(next);
        bridge_.setPrefBool("sound_enabled", next);
        audio_.playButton();
        return;
    }

    Vec3 rayOrigin, rayDir;
    renderer_.camera().getPickRay(screenX, screenYTopDown, static_cast<float>(screenW_), static_cast<float>(screenH_),
                                  rayOrigin, rayDir);
    float halfTrackD = static_cast<float>(sim_.boardDepth()) * 0.5f + 2.0f;
    float frontZ = halfTrackD + 8.4f;
    int cols = clampVal(sim_.colCount(), 1, kMaxQueues);
    float spacingX = sim_.laneSpacing();
    float startX = -0.5f * (cols - 1) * spacingX;

    Vec3 voxelHit, rayHit;
    if (boosterMode_ == BoosterMode::SUPER_SHOOTER_SELECT) {
        int chosenColor = 0;
        if (intersectRayHorizontalPlane(rayOrigin, rayDir, 0.95f, voxelHit)) {
            int gx = static_cast<int>(std::floor(voxelHit.x + sim_.boardWidth() * 0.5f));
            int gz = static_cast<int>(std::floor(voxelHit.z + sim_.boardDepth() * 0.5f));
            chosenColor = sim_.voxelColorAt(gx, gz);
        }
        if (chosenColor <= 0 && intersectRayHorizontalPlane(rayOrigin, rayDir, 0.0f, rayHit)) {
            int gx = static_cast<int>(std::floor(rayHit.x + sim_.boardWidth() * 0.5f));
            int gz = static_cast<int>(std::floor(rayHit.z + sim_.boardDepth() * 0.5f));
            chosenColor = sim_.voxelColorAt(gx, gz);
            if (chosenColor <= 0) {
                int pCol = -1, pRow = -1;
                if (pickQueuePodAt(rayHit.x, rayHit.z, cols, startX, spacingX, frontZ, pCol, pRow)) {
                    const PodDef& pod = sim_.queues()[pCol][pRow];
                    if (!pod.isQuestion) chosenColor = static_cast<int>(pod.colorId);
                }
            }
        }
        if (chosenColor > 0 && sim_.useSuperShooter(static_cast<uint8_t>(chosenColor))) {
            saveCharges();
            audio_.playButton();
            bridge_.triggerHapticTick();
        }
        boosterMode_ = BoosterMode::NONE;
        return;
    }

    if (boosterMode_ == BoosterMode::HAND_SELECT) {
        if (intersectRayHorizontalPlane(rayOrigin, rayDir, 0.0f, rayHit)) {
            int pCol = -1, pRow = -1;
            if (pickQueuePodAt(rayHit.x, rayHit.z, cols, startX, spacingX, frontZ, pCol, pRow)) {
                if (sim_.useHandPick(pCol, pRow)) {
                    saveCharges();
                    selectedQueueCol_ = pCol;
                    selectionFlashTimer_ = 0.28f;
                    audio_.playAxolotlTap();
                    bridge_.triggerHapticTick();
                }
            }
        }
        boosterMode_ = BoosterMode::NONE;
        return;
    }

    if (intersectRayHorizontalPlane(rayOrigin, rayDir, 0.0f, rayHit)) {
        if (std::fabs(rayHit.z - frontZ) <= 3.1f) {
            int bestCol = -1;
            float bestDist = spacingX * 0.52f;
            for (int c = 0; c < cols; ++c) {
                float cx = startX + c * spacingX;
                float dist = std::fabs(rayHit.x - cx);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestCol = c;
                }
            }
            if (bestCol >= 0) {
                selectedQueueCol_ = bestCol;
                selectionFlashTimer_ = 0.28f;
                audio_.playAxolotlTap();
                if (!sim_.tapQueueColumn(bestCol)) {
                    if (sim_.activeSlotCount() >= sim_.dockCapacity()) {
                        slotFullWarnTimer_ = 1.1f;
                    }
                }
            }
        }
    }
}

void AxolotlApp::renderFrame(float rawDt) {
    if (!initialized_) return;
    float unclampedDt = (rawDt > 0.0001f && rawDt < 0.25f) ? rawDt : (1.0f / 60.0f);
    float dt = std::min(unclampedDt, 0.05f);
    lastFrameDt_ = dt;
    homeElapsed_ += dt;

    fpsAccum_ += unclampedDt;
    ++fpsFrames_;
    if (fpsAccum_ >= 0.35f) {
        displayFps_ = static_cast<float>(fpsFrames_) / fpsAccum_;
        displayFrameMs_ = (fpsAccum_ * 1000.0f) / static_cast<float>(fpsFrames_);
        fpsAccum_ = 0.0f;
        fpsFrames_ = 0;
    }

    if (screenMode_ == ScreenMode::HOME) {
        if (std::fabs(homeVelocityY_) > 1.0f) {
            homeScrollY_ = clampf(homeScrollY_ + homeVelocityY_ * dt, 0.0f, homeMaxScrollY_);
            homeVelocityY_ *= (1.0f - std::min(1.0f, dt * 6.5f));
        }
        renderer_.renderBackdropOnly(screenW_, screenH_);
        renderHomeScreen();
        last2dDrawCalls_ = batch2D_.drawCallsThisFrame();
        lastTotalDrawCalls_ = renderer_.drawCallsThisFrame() + last2dDrawCalls_;
        return;
    }

    if (selectionFlashTimer_ > 0.0f) selectionFlashTimer_ = std::max(0.0f, selectionFlashTimer_ - dt);
    if (slotFullWarnTimer_ > 0.0f) slotFullWarnTimer_ = std::max(0.0f, slotFullWarnTimer_ - dt);

    simAccumulator_ += dt * speedMultiplier_;
    while (simAccumulator_ >= fixedStep_) {
        sim_.step(fixedStep_);
        simAccumulator_ -= fixedStep_;
    }

    if (sim_.boardWidth() != lastBoardW_ || sim_.boardDepth() != lastBoardD_) {
        lastBoardW_ = sim_.boardWidth();
        lastBoardD_ = sim_.boardDepth();
        renderer_.updateCameraFraming(lastBoardW_, lastBoardD_, screenW_, screenH_);
    }

    if (sim_.isLevelWon()) {
        boosterMode_ = BoosterMode::NONE;
        if (winRecordedForStage_ != sim_.currentLevelId()) {
            winRecordedForStage_ = sim_.currentLevelId();
            completedLevels_.insert(sim_.currentLevelId());
            int unlockedNext = std::min(totalStages_, sim_.currentLevelId() + 1);
            highestUnlockedLevel_ = std::max(highestUnlockedLevel_, unlockedNext);
            selectedHomeLevel_ = unlockedNext;
            saveProgression();
        }
    }

    renderer_.syncVoxelMeshIfDirty(sim_);
    auto events = sim_.drainSoundEvents();
    for (size_t i = 0; i < events.size(); ++i) {
        audio_.playCue(events[i].cue, events[i].comboStep, events[i].maxBites);
    }
    if (sim_.drainHapticTicks() > 0) {
        bridge_.triggerHapticTick();
    }

    renderer_.render(
        dt,
        sim_,
        screenW_,
        screenH_,
        selectedQueueCol_,
        selectionFlashTimer_,
        boosterMode_ == BoosterMode::HAND_SELECT,
        boosterMode_ == BoosterMode::SUPER_SHOOTER_SELECT
    );
    renderGameplayHud();
    last2dDrawCalls_ = batch2D_.drawCallsThisFrame();
    lastTotalDrawCalls_ = renderer_.drawCallsThisFrame() + last2dDrawCalls_;
}

float AxolotlApp::homeNodeCenterX(int levelId, const RectF& area) const {
    float wave = std::sin(static_cast<float>(levelId) * 0.78f);
    return area.x + area.w * 0.48f + wave * area.w * 0.19f;
}

float AxolotlApp::homeNodeCenterY(int levelId, const RectF& area, float step) const {
    return area.y + step * (static_cast<float>(levelId) - 0.35f) - homeScrollY_;
}

void AxolotlApp::renderFpsOverlay(float w, float h, float uiScale, float topAnchorY) {
    if (!showFps_) return;
    char buf[64];
    int fpsInt = static_cast<int>(std::round(displayFps_));
    std::snprintf(buf, sizeof(buf), "%d FPS | %.1fms | %d DC", fpsInt, displayFrameMs_, lastTotalDrawCalls_);
    std::string txt(buf);

    float scale = uiScale * 0.56f;
    float tw = 0.0f, th = 0.0f;
    batch2D_.measureText(txt, scale, tw, th);
    float padX = w * 0.018f;
    float padY = h * 0.007f;
    float boxW = tw + padX * 2.0f;
    float boxH = th + padY * 2.0f;
    float boxX = w * 0.024f;
    float boxY = topAnchorY - boxH - h * 0.008f;

    batch2D_.drawSolidRect(boxX, boxY, boxW, boxH, Color4(0.05f, 0.08f, 0.20f, 0.78f));
    batch2D_.drawCenteredText(RectF(boxX, boxY, boxW, boxH), txt, scale,
                              (fpsInt >= 50) ? kColFpsOnText : ((fpsInt >= 30) ? kColTagGold : kColSlotWarn));
}

void AxolotlApp::renderHomeScreen() {
    float w = static_cast<float>(screenW_);
    float h = static_cast<float>(screenH_);
    float uiScale = clampf(w / 460.0f, 1.1f, 3.2f);
    float cScale = clampf(uiScale * 0.36f, 0.45f, 1.0f);

    batch2D_.begin(screenW_, screenH_);

    // Top Header Ribbon (sized cleanly between GFX+FPS on left and Sound on right)
    float ribW = w * 0.52f;
    float ribH = h * 0.080f;
    float ribX = (w - ribW) * 0.5f;
    float ribY = h - h * 0.098f;
    batch2D_.drawNinePatch(UI_RIBBON, ribX, ribY, ribW, ribH, cScale);
    batch2D_.drawCenteredText(RectF(ribX, ribY + ribH * 0.25f, ribW, ribH * 0.65f),
                              "AXOLOTL FLOW", uiScale * 0.96f, kColWhite);

    char subBuf[96];
    std::snprintf(subBuf, sizeof(subBuf), "Cleared %d / %d  \xE2\x80\xA2  Unlocked Lv %d",
                  static_cast<int>(completedLevels_.size()), totalStages_, highestUnlockedLevel_);
    batch2D_.drawCenteredText(RectF(0.0f, ribY - h * 0.028f, w, h * 0.030f),
                              subBuf, uiScale * 0.72f, kColSubText);

    // GPU Quality toggle in top-left (HI -> MD -> LO)
    UiRegionId gfxPatch = (pressedButtonId_ == 7) ? UI_BUTTON_SQUARE_CLICKED
                          : ((gpuQuality_ == GpuQuality::FAST) ? UI_BUTTON_SQUARE_HOVER : UI_BUTTON_SQUARE_IDLE);
    Color4 gfxTint = (gpuQuality_ == GpuQuality::HIGH) ? kColWhite
                     : ((gpuQuality_ == GpuQuality::BALANCED) ? kColBalancedTint : kColFastTint);
    Color4 gfxTextCol = (gpuQuality_ == GpuQuality::HIGH) ? kColWhite
                        : ((gpuQuality_ == GpuQuality::BALANCED) ? kColBalancedText : kColFastText);
    batch2D_.drawNinePatch(gfxPatch, btnHomeGfx_, cScale, gfxTint);
    batch2D_.drawCenteredText(RectF(btnHomeGfx_.x, btnHomeGfx_.y + btnHomeGfx_.h * 0.48f, btnHomeGfx_.w, btnHomeGfx_.h * 0.44f),
                              "GFX", uiScale * 0.54f, kColWhite);
    batch2D_.drawCenteredText(RectF(btnHomeGfx_.x, btnHomeGfx_.y + btnHomeGfx_.h * 0.08f, btnHomeGfx_.w, btnHomeGfx_.h * 0.46f),
                              gpuQualityShortTag(gpuQuality_), uiScale * 0.66f, gfxTextCol);

    // FPS Counter toggle right next to GFX
    UiRegionId fpsPatch = (pressedButtonId_ == 8) ? UI_BUTTON_SQUARE_CLICKED
                          : (showFps_ ? UI_BUTTON_SQUARE_HOVER : UI_BUTTON_SQUARE_IDLE);
    batch2D_.drawNinePatch(fpsPatch, btnHomeFps_, cScale, showFps_ ? kColFpsOnTint : kColWhite);
    batch2D_.drawCenteredText(RectF(btnHomeFps_.x, btnHomeFps_.y + btnHomeFps_.h * 0.48f, btnHomeFps_.w, btnHomeFps_.h * 0.44f),
                              "FPS", uiScale * 0.54f, kColWhite);
    batch2D_.drawCenteredText(RectF(btnHomeFps_.x, btnHomeFps_.y + btnHomeFps_.h * 0.08f, btnHomeFps_.w, btnHomeFps_.h * 0.46f),
                              showFps_ ? "ON" : "OFF", uiScale * 0.64f, showFps_ ? kColFpsOnText : kColFpsOffText);

    // Sound button in top-right
    UiRegionId soundPatch = (pressedButtonId_ == 2) ? UI_BUTTON_SQUARE_CLICKED : UI_BUTTON_SQUARE_IDLE;
    batch2D_.drawNinePatch(soundPatch, btnHomeSound_, cScale);
    batch2D_.drawIcon(audio_.isEnabled() ? UI_ICONS_SOUND_ON : UI_ICONS_SOUND_OFF,
                      btnHomeSound_.x + btnHomeSound_.w * 0.5f,
                      btnHomeSound_.y + btnHomeSound_.h * 0.5f,
                      btnHomeSound_.w * 0.54f);

    // Scissored vertical progression path viewport
    batch2D_.setScissor(true, homePathArea_.x, homePathArea_.y, homePathArea_.w, homePathArea_.h);

    float step = homeNodeStepPx(h);
    float nodeSz = homeNodeSizePx(w, h);
    int maxLv = homeMaxDisplayedLevel();

    int firstVisible = std::max(1, static_cast<int>((homeScrollY_ - nodeSz) / step));
    int lastVisible = std::min(maxLv, static_cast<int>((homeScrollY_ + homePathArea_.h + step) / step) + 2);

    for (int lvl = firstVisible; lvl < lastVisible; ++lvl) {
        float x1 = homeNodeCenterX(lvl, homePathArea_);
        float y1 = homeNodeCenterY(lvl, homePathArea_, step);
        float x2 = homeNodeCenterX(lvl + 1, homePathArea_);
        float y2 = homeNodeCenterY(lvl + 1, homePathArea_, step);
        bool unlockedSeg = (lvl + 1) <= highestUnlockedLevel_;
        drawPathConnector(x1, y1, x2, y2, nodeSz * 0.24f, kColTrackBorder);
        drawPathConnector(x1, y1, x2, y2, nodeSz * 0.14f, unlockedSeg ? kColTrackUnlocked : kColTrackLocked);
    }

    for (int lvl = firstVisible; lvl <= lastVisible; ++lvl) {
        float nx = homeNodeCenterX(lvl, homePathArea_);
        float ny = homeNodeCenterY(lvl, homePathArea_, step);
        bool isCompleted = (completedLevels_.find(lvl) != completedLevels_.end());
        bool isUnlocked = (lvl <= highestUnlockedLevel_);
        bool isSelected = (lvl == selectedHomeLevel_);
        float pulse = isSelected ? (1.08f + 0.05f * std::sin(homeElapsed_ * 4.5f)) : 1.0f;
        float sz = nodeSz * pulse;

        if (isSelected) {
            batch2D_.drawNinePatch(UI_ICON_PANEL_BIG, nx - sz * 0.62f, ny - sz * 0.62f,
                                   sz * 1.24f, sz * 1.24f, cScale, kColSelGlow);
        }

        UiRegionId nodePatch = isSelected ? UI_BUTTON_SQUARE_HOVER
                                          : (isCompleted ? UI_BUTTON_SQUARE_IDLE : UI_ICON_PANEL_SMALL);
        Color4 nodeTint = isSelected ? kColNodeSel
                          : (isCompleted ? kColNodeComp : (isUnlocked ? kColWhite : kColNodeLock));
        batch2D_.drawNinePatch(nodePatch, nx - sz * 0.5f, ny - sz * 0.5f, sz, sz, cScale, nodeTint);

        batch2D_.drawCenteredText(RectF(nx - sz * 0.5f, ny - sz * 0.5f, sz, sz),
                                  std::to_string(lvl),
                                  uiScale * (isSelected ? 1.08f : 0.92f),
                                  isUnlocked ? kColWhite : kColNodeLockText);

        float starSz = sz * 0.36f;
        if (isCompleted) {
            batch2D_.drawIcon(UI_STAR_FILLED, nx + sz * 0.36f, ny + sz * 0.36f, starSz);
        } else if (!isUnlocked) {
            batch2D_.drawIcon(UI_STAR_EMPTY, nx + sz * 0.36f, ny + sz * 0.36f, starSz * 0.9f, kColStarLock);
        }

        if (isSelected) {
            const char* tag = (lvl == highestUnlockedLevel_) ? "CURRENT" : "SELECTED";
            batch2D_.drawCenteredText(RectF(nx - sz, ny - sz * 0.82f, sz * 2.0f, sz * 0.30f),
                                      tag, uiScale * 0.66f, kColTagGold);
        }
    }

    if (homeMaxScrollY_ > 20.0f) {
        float sbW = w * 0.026f;
        float sbX = homePathArea_.x + homePathArea_.w - sbW;
        batch2D_.drawNinePatch(UI_SCROLLBAR_VERTICAL, sbX, homePathArea_.y + 8.0f, sbW, homePathArea_.h - 16.0f, cScale * 0.7f);
        float frac = clampf(homeScrollY_ / homeMaxScrollY_, 0.0f, 1.0f);
        float thumbH = std::max(sbW * 1.8f, homePathArea_.h * 0.12f);
        float thumbY = homePathArea_.y + 8.0f + frac * (homePathArea_.h - 16.0f - thumbH);
        batch2D_.drawNinePatch(UI_SCROLLBAR_SLIDER, sbX, thumbY, sbW, thumbH, cScale * 0.7f);
    }

    batch2D_.setScissor(false);

    // Bottom prominent PLAY footer
    float footerTop = btnHomePlay_.y + btnHomePlay_.h + h * 0.016f;
    batch2D_.drawNinePatch(UI_POP_UP_WINDOW, -w * 0.04f, -h * 0.03f, w * 1.08f, footerTop + h * 0.03f,
                           cScale, kColHomeFooter);

    UiRegionId playPatch = (pressedButtonId_ == 1) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE;
    batch2D_.drawNinePatch(playPatch, btnHomePlay_, cScale, kColPlayTint);
    batch2D_.drawIcon(UI_ICONS_PLAY,
                      btnHomePlay_.x + btnHomePlay_.w * 0.16f,
                      btnHomePlay_.y + btnHomePlay_.h * 0.52f,
                      btnHomePlay_.h * 0.56f);
    batch2D_.drawCenteredText(
        RectF(btnHomePlay_.x + btnHomePlay_.w * 0.14f, btnHomePlay_.y, btnHomePlay_.w * 0.78f, btnHomePlay_.h),
        "PLAY LEVEL " + std::to_string(selectedHomeLevel_),
        uiScale * 1.08f, kColWhite);

    renderFpsOverlay(w, h, uiScale, btnHomeGfx_.y);
    batch2D_.end();
}

void AxolotlApp::drawPathConnector(float x1, float y1, float x2, float y2, float thickness, const Color4& color) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    float len = clampf(std::sqrt(dx * dx + dy * dy), 1.0f, 2000.0f);
    float angleRad = std::atan2(dy, dx);
    batch2D_.drawRotatedWhite(x1, y1 - thickness * 0.5f, 0.0f, thickness * 0.5f, len, thickness, angleRad, color);
}

void AxolotlApp::renderGameplayHud() {
    float w = static_cast<float>(screenW_);
    float h = static_cast<float>(screenH_);
    float uiScale = clampf(w / 460.0f, 1.1f, 3.2f);
    float cScale = clampf(uiScale * 0.34f, 0.42f, 0.95f);

    int totalV = std::max(1, sim_.totalVoxels());
    int clearedV = clampVal(totalV - sim_.aliveVoxels(), 0, totalV);
    float progressFrac = static_cast<float>(clearedV) / static_cast<float>(totalV);
    int progressPct = clampVal(static_cast<int>(progressFrac * 100.0f), 0, 100);

    float barW = w * 0.34f;
    float barH = h * 0.022f;
    float barX = (w - barW) * 0.5f;
    float barY = btnSpeed_.y - barH * 0.25f;
    float footerH = btnAddTray_.y * 2.0f + btnAddTray_.h;

    batch2D_.begin(screenW_, screenH_);

    // Lower sky-blue dock background
    batch2D_.drawNinePatch(UI_POP_UP_WINDOW, -w * 0.03f, -h * 0.02f, w * 1.06f, footerH + h * 0.025f,
                           cScale, kColHudFooter);

    // Top HUD buttons
    batch2D_.drawNinePatch((pressedButtonId_ == 3) ? UI_BUTTON_SQUARE_CLICKED : UI_BUTTON_SQUARE_IDLE, btnHome_, cScale);
    batch2D_.drawIcon(UI_ICONS_HOME,
                      btnHome_.x + btnHome_.w * 0.5f,
                      btnHome_.y + btnHome_.h * 0.52f,
                      std::min(btnHome_.w, btnHome_.h) * 0.56f);

    UiRegionId speedPatch = (pressedButtonId_ == 4) ? UI_BUTTON_WIDE_CLICKED
                            : ((speedMultiplier_ > 1.5f) ? UI_BUTTON_WIDE_HOVER : UI_BUTTON_WIDE_IDLE);
    batch2D_.drawNinePatch(speedPatch, btnSpeed_, cScale, (speedMultiplier_ > 1.5f) ? kColSpeedOn : kColWhite);

    UiRegionId cbPatch = (pressedButtonId_ == 5) ? UI_BUTTON_WIDE_CLICKED
                         : (colorblindMode_ ? UI_BUTTON_WIDE_HOVER : UI_BUTTON_WIDE_IDLE);
    batch2D_.drawNinePatch(cbPatch, btnColorblind_, cScale, colorblindMode_ ? kColCbOn : kColWhite);

    batch2D_.drawNinePatch((pressedButtonId_ == 6) ? UI_BUTTON_SQUARE_CLICKED : UI_BUTTON_SQUARE_IDLE, btnSound_, cScale);
    batch2D_.drawIcon(audio_.isEnabled() ? UI_ICONS_SOUND_ON : UI_ICONS_SOUND_OFF,
                      btnSound_.x + btnSound_.w * 0.5f,
                      btnSound_.y + btnSound_.h * 0.52f,
                      std::min(btnSound_.w, btnSound_.h) * 0.56f);

    batch2D_.drawCenteredText(btnSpeed_, (speedMultiplier_ > 1.5f) ? ">> 2x" : "> 1x", uiScale * 0.78f, kColWhite);
    batch2D_.drawCenteredText(btnColorblind_, colorblindMode_ ? "TAGS" : "CLR", uiScale * 0.78f, kColWhite);

    // Top-center Level title + progress bar
    std::string levelTitle = "Level " + std::to_string(sim_.currentLevelId());
    float tw = 0.0f, th = 0.0f;
    batch2D_.measureText(levelTitle, uiScale * 1.02f, tw, th);
    batch2D_.drawText(levelTitle, (w - tw) * 0.5f, btnSpeed_.y + btnSpeed_.h * 0.98f, uiScale * 1.02f, kColWhite);

    batch2D_.drawNinePatch(UI_SCROLLBAR_HORIZONTAL, barX, barY, barW, barH, cScale * 0.6f);
    if (progressFrac > 0.005f) {
        float fillPad = barH * 0.18f;
        float fillW = std::max(fillPad * 2.0f, (barW - fillPad * 2.0f) * progressFrac);
        batch2D_.drawSolidRect(barX + fillPad, barY + fillPad, fillW, barH - fillPad * 2.0f, kColBarFill);
    }

    std::string pctLabel = (sim_.totalKeys() > 0)
        ? (std::to_string(progressPct) + "%   Keys " + std::to_string(sim_.keysCollected()) + "/" + std::to_string(sim_.totalKeys()))
        : (std::to_string(progressPct) + "%");
    batch2D_.measureText(pctLabel, uiScale * 0.70f, tw, th);
    batch2D_.drawText(pctLabel, (w - tw) * 0.5f, barY + barH * 0.85f, uiScale * 0.70f, kColWhite);

    // Active rock-cave slots counter
    float halfTrackD = static_cast<float>(sim_.boardDepth()) * 0.5f + 2.0f;
    Vec3 slotProj = renderer_.projectWorldToScreen(Vec3(0.0f, 1.8f, halfTrackD + 1.2f), w, h);
    std::string slotHeader = (slotFullWarnTimer_ > 0.0f)
        ? ("SLOTS FULL (" + std::to_string(sim_.activeSlotCount()) + "/" + std::to_string(sim_.dockCapacity()) + ")")
        : (std::to_string(sim_.activeSlotCount()) + "/" + std::to_string(sim_.dockCapacity()));
    batch2D_.measureText(slotHeader, uiScale * 0.95f, tw, th);
    batch2D_.drawText(slotHeader, slotProj.x - tw * 0.5f, slotProj.y + th * 0.5f, uiScale * 0.95f,
                      (slotFullWarnTimer_ > 0.0f) ? kColSlotWarn : kColWhite);

    // Floating status badges on active axolotls
    const auto& units = sim_.units();
    for (size_t i = 0; i < units.size(); ++i) {
        const AxolotlUnit& u = units[i];
        if (u.state == UnitState::INACTIVE) continue;
        Vec3 p = renderer_.projectWorldToScreen(Vec3(u.worldX, u.worldY + 2.0f, u.worldZ + 0.6f), w, h);
        bool isMax = (u.state == UnitState::DIVING_TO_HOLE || u.remainingBites <= 0);
        int cid = clampVal(static_cast<int>(u.colorId), 0, kPaletteSize - 1);
        std::string tag = isMax ? "MAX!"
                                : (colorblindMode_ ? (std::string(kColorSymbols[cid]) + std::to_string(u.remainingBites))
                                                   : std::to_string(u.remainingBites));
        batch2D_.measureText(tag, uiScale * 0.86f, tw, th);
        batch2D_.drawText(tag, p.x - tw * 0.5f, p.y + th * 0.5f, uiScale * 0.86f, isMax ? kColUnitMax : kColWhite);
    }

    // Numbered capacity badges on queued axolotls
    int cols = clampVal(sim_.colCount(), 1, kMaxQueues);
    float spacingX = sim_.laneSpacing();
    float startX = -0.5f * (cols - 1) * spacingX;
    float frontZ = halfTrackD + 8.4f;
    const auto& queues = sim_.queues();
    const auto& stepTimers = sim_.queueStepTimers();
    const auto& stepStartRows = sim_.queueStepStartRows();

    for (int c = 0; c < cols; ++c) {
        const auto& q = queues[c];
        int visible = std::min<int>(static_cast<int>(q.size()), 3);
        for (int r = 0; r < visible; ++r) {
            const PodDef& pod = q[r];
            float pz = renderer_.queuePodAnimatedZ(frontZ, r, stepTimers[c], stepStartRows[c]);
            Vec3 p = renderer_.projectWorldToScreen(Vec3(startX + c * spacingX, 1.95f, pz + 0.4f), w, h);
            int cid = clampVal(static_cast<int>(pod.colorId), 0, kPaletteSize - 1);
            std::string tag;
            if (pod.isQuestion) tag = "?";
            else if (pod.freezeCount > 0) tag = "ICE:" + std::to_string(pod.freezeCount);
            else if (pod.chainId > 0) tag = "L:" + std::to_string(pod.bites);
            else if (colorblindMode_) tag = std::string(kColorSymbols[cid]) + std::to_string(pod.bites);
            else tag = std::to_string(pod.bites);

            bool isFrontOrHand = (r == 0 || boosterMode_ == BoosterMode::HAND_SELECT);
            float tScale = uiScale * (isFrontOrHand ? 0.96f : 0.76f);
            float alpha = isFrontOrHand ? 1.0f : 0.68f;
            Color4 col(1.0f, 1.0f, 1.0f, alpha);
            if (pod.freezeCount > 0) col = Color4(0.60f, 0.95f, 1.0f, alpha);
            else if (pod.isQuestion) col = Color4(0.88f, 0.80f, 1.0f, alpha);
            else if (pod.chainId > 0) col = Color4(1.0f, 0.88f, 0.35f, alpha);

            batch2D_.measureText(tag, tScale, tw, th);
            batch2D_.drawText(tag, p.x - tw * 0.5f, p.y + th * 0.5f, tScale, col);
        }
    }

    // Bottom Power-Ups buttons
    const PowerUpCharges& chg = sim_.powerUpCharges();
    drawBoosterButton(btnAddTray_, "+TRAY", chg.addTray, sim_.canUseAddTray(), false, pressedButtonId_ == 20, kColWhite, uiScale, cScale);
    drawBoosterButton(btnHand_, "HAND", chg.hand, sim_.canUseHandPick(), boosterMode_ == BoosterMode::HAND_SELECT, pressedButtonId_ == 21, kColHandTint, uiScale, cScale);
    drawBoosterButton(btnShuffle_, "SHUF", chg.shuffle, sim_.canUseShuffle(), false, pressedButtonId_ == 22, kColShufTint, uiScale, cScale);
    drawBoosterButton(btnSuperShooter_, "BLAST", chg.superShooter, sim_.canUseSuperShooter(), boosterMode_ == BoosterMode::SUPER_SHOOTER_SELECT, pressedButtonId_ == 23, kColBlastTint, uiScale, cScale);

    if (boosterMode_ != BoosterMode::NONE) {
        RectF banner(w * 0.05f, footerH + h * 0.008f, w * 0.90f, h * 0.044f);
        batch2D_.drawNinePatch(UI_ICON_PANEL_SMALL, banner, cScale, kColBannerBg);
        const char* hint = (boosterMode_ == BoosterMode::HAND_SELECT)
            ? "HAND ACTIVE: Tap any queued axolotl (Tap HAND/outside to cancel)"
            : "SUPER BLAST: Tap any color on board or axolotl (Tap outside to cancel)";
        batch2D_.drawCenteredText(banner, hint, uiScale * 0.72f, kColBannerText);
    }

    if (sim_.isLevelWon() || (sim_.isLevelFailed() && boosterMode_ == BoosterMode::NONE)) {
        batch2D_.drawSolidRect(0.0f, 0.0f, w, h, kColModalScrim);
        batch2D_.drawNinePatch(UI_POP_UP_WINDOW, RectF(w * 0.08f, h * 0.27f, w * 0.84f, h * 0.39f), cScale);

        float modalRibX = w * 0.14f;
        float modalRibY = h * 0.59f;
        float modalRibW = w * 0.72f;
        float modalRibH = h * 0.080f;
        batch2D_.drawNinePatch(UI_RIBBON, modalRibX, modalRibY, modalRibW, modalRibH, cScale);

        if (sim_.isLevelWon()) {
            batch2D_.drawCenteredText(RectF(modalRibX, modalRibY + modalRibH * 0.22f, modalRibW, modalRibH * 0.68f),
                                      "LEVEL " + std::to_string(sim_.currentLevelId()) + " CLEARED!",
                                      uiScale * 1.12f, kColWhite);

            float starSz = w * 0.11f;
            float starY = h * 0.525f;
            batch2D_.drawIcon(UI_STAR_FILLED, w * 0.34f, starY, starSz * 0.88f);
            batch2D_.drawIcon(UI_STAR_FILLED, w * 0.50f, starY + starSz * 0.12f, starSz * 1.08f);
            batch2D_.drawIcon(UI_STAR_FILLED, w * 0.66f, starY, starSz * 0.88f);

            batch2D_.drawNinePatch((pressedButtonId_ == 10) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE,
                                   btnModalPrimary_, cScale, kColPlayTint);
            batch2D_.drawIcon(UI_ICONS_PLAY,
                              btnModalPrimary_.x + btnModalPrimary_.w * 0.15f,
                              btnModalPrimary_.y + btnModalPrimary_.h * 0.52f,
                              btnModalPrimary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalPrimary_.x + btnModalPrimary_.w * 0.12f, btnModalPrimary_.y, btnModalPrimary_.w * 0.80f, btnModalPrimary_.h),
                "NEXT LEVEL", uiScale * 0.98f, kColWhite);

            batch2D_.drawNinePatch((pressedButtonId_ == 11) ? UI_BUTTON_WIDE_CLICKED : UI_BUTTON_WIDE_IDLE,
                                   btnModalSecondary_, cScale);
            batch2D_.drawIcon(UI_ICONS_HOME,
                              btnModalSecondary_.x + btnModalSecondary_.w * 0.18f,
                              btnModalSecondary_.y + btnModalSecondary_.h * 0.52f,
                              btnModalSecondary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalSecondary_.x + btnModalSecondary_.w * 0.16f, btnModalSecondary_.y, btnModalSecondary_.w * 0.78f, btnModalSecondary_.h),
                "HOME", uiScale * 0.88f, kColWhite);
        } else {
            batch2D_.drawCenteredText(RectF(modalRibX, modalRibY + modalRibH * 0.22f, modalRibW, modalRibH * 0.68f),
                                      "LEVEL FAILED", uiScale * 1.15f, kColWhite);

            batch2D_.drawCenteredText(RectF(w * 0.12f, h * 0.495f, w * 0.76f, h * 0.065f),
                                      "All cave slots blocked - Retry or use a Power-Up!",
                                      uiScale * 0.76f, kColFailBody);

            batch2D_.drawNinePatch((pressedButtonId_ == 10) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE,
                                   btnModalPrimary_, cScale, kColRetryTint);
            batch2D_.drawIcon(UI_ICONS_RESTART,
                              btnModalPrimary_.x + btnModalPrimary_.w * 0.15f,
                              btnModalPrimary_.y + btnModalPrimary_.h * 0.52f,
                              btnModalPrimary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalPrimary_.x + btnModalPrimary_.w * 0.12f, btnModalPrimary_.y, btnModalPrimary_.w * 0.80f, btnModalPrimary_.h),
                "RETRY", uiScale * 0.98f, kColWhite);

            batch2D_.drawNinePatch((pressedButtonId_ == 11) ? UI_BUTTON_WIDE_CLICKED : UI_BUTTON_WIDE_IDLE,
                                   btnModalSecondary_, cScale);
            batch2D_.drawIcon(UI_ICONS_HOME,
                              btnModalSecondary_.x + btnModalSecondary_.w * 0.18f,
                              btnModalSecondary_.y + btnModalSecondary_.h * 0.52f,
                              btnModalSecondary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalSecondary_.x + btnModalSecondary_.w * 0.16f, btnModalSecondary_.y, btnModalSecondary_.w * 0.78f, btnModalSecondary_.h),
                "HOME", uiScale * 0.88f, kColWhite);
        }
    }

    renderFpsOverlay(w, h, uiScale, btnHome_.y);
    batch2D_.end();
}

void AxolotlApp::drawBoosterButton(const RectF& r, const std::string& label, int charges,
                                   bool enabled, bool activeMode, bool pressed,
                                   const Color4& tintColor, float uiScale, float cScale) {
    UiRegionId patch = pressed ? UI_BUTTON_WIDE_CLICKED
                               : (activeMode ? UI_BUTTON_WIDE_HOVER : UI_BUTTON_WIDE_IDLE);
    Color4 finalTint = activeMode ? kColBoosterActive : (enabled ? tintColor : kColBoosterDisabled);
    batch2D_.drawNinePatch(patch, r, cScale, finalTint);
    Color4 textCol = activeMode ? kColBoosterActiveText : (enabled ? kColWhite : kColBoosterDisText);
    batch2D_.drawCenteredText(r, label + " (" + std::to_string(charges) + ")", uiScale * 0.74f, textCol);
}

}  // namespace axolotl
