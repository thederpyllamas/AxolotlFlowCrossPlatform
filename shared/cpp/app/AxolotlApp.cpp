#include "AxolotlApp.hpp"

#include <algorithm>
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
const Color4 kColFpsOnTint(0.74f, 1.0f, 0.86f, 1.0f);
const Color4 kColFpsOnText(0.45f, 1.0f, 0.65f, 1.0f);
const Color4 kColFpsOffText(0.76f, 0.82f, 0.94f, 1.0f);
const Color4 kColNodeSel(1.0f, 1.0f, 0.96f, 1.0f);
const Color4 kColNodeComp(0.60f, 0.84f, 0.72f, 1.0f);
const Color4 kColNodeUnlocked(0.70f, 0.76f, 0.90f, 1.0f);
const Color4 kColNodeLock(0.42f, 0.47f, 0.68f, 0.78f);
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

void formatScore(int score, char* buf, size_t bufSize) {
    std::string s = std::to_string(std::max(0, score));
    std::string out;
    out.reserve(s.size() + 4);
    int count = 0;
    for (int i = static_cast<int>(s.size()) - 1; i >= 0; --i) {
        if (count > 0 && (count % 3) == 0) out.push_back(',');
        out.push_back(s[static_cast<size_t>(i)]);
        ++count;
    }
    std::reverse(out.begin(), out.end());
    std::snprintf(buf, bufSize, "%s", out.c_str());
}

}  // namespace

AxolotlApp::AxolotlApp(PlatformBridge& bridge) : bridge_(bridge) {
    soundEventsScratch_.reserve(32);
}

AxolotlApp::~AxolotlApp() {
    shutdown();
}

bool AxolotlApp::init(int screenW, int screenH) {
    if (initialized_) return true;
    screenW_ = std::max(1, screenW);
    screenH_ = std::max(1, screenH);
    displayDensity_ = std::max(0.5f, bridge_.getDisplayDensity());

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

    std::vector<uint8_t> palBytes;
    if (bridge_.readAsset("levels/level_color_palettes.json", palBytes)) {
        std::string palJson(palBytes.begin(), palBytes.end());
        LevelLoader::loadPaletteRegistry(palJson);
    }

    PowerUpCharges charges;
    charges.addTray = bridge_.getPrefInt("chg_add_tray", 2);
    charges.hand = bridge_.getPrefInt("chg_hand", 2);
    charges.shuffle = bridge_.getPrefInt("chg_shuffle", 2);
    charges.superShooter = bridge_.getPrefInt("chg_blast", 2);
    sim_.setPowerUpCharges(charges);

    loadProgression();
    loadStage(selectedHomeLevel_);

    if (!renderer_.init()) {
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
    sim_.setLandscapeLayout(screenW_ > screenH_);
    layoutButtons(screenW_, screenH_);
    renderer_.updateCameraFraming(sim_, screenW_, screenH_, displayDensity_);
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
    sim_.setLandscapeLayout(screenW_ > screenH_);
    layoutButtons(screenW_, screenH_);
    renderer_.updateCameraFraming(sim_, screenW_, screenH_, displayDensity_);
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

void AxolotlApp::recomputeTotalStars() {
    int sum = 0;
    for (auto it = completedLevels_.begin(); it != completedLevels_.end(); ++it) {
        auto recIt = stageRecords_.find(*it);
        int stars = (recIt != stageRecords_.end() && recIt->second.bestStars > 0) ? recIt->second.bestStars : 1;
        sum += clampVal(stars, 1, 3);
    }
    totalEarnedStars_ = sum;
}

StageRecord AxolotlApp::stageRecordFor(int levelId) const {
    auto it = stageRecords_.find(levelId);
    if (it != stageRecords_.end()) return it->second;
    return StageRecord{};
}

void AxolotlApp::loadProgression() {
    highestUnlockedLevel_ = clampVal(bridge_.getPrefInt("highest_unlocked_level", 1), 1, totalStages_);
    std::string saved = bridge_.getPrefString("completed_levels", "");
    completedLevels_.clear();
    {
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
    }

    stageRecords_.clear();
    std::string recSaved = bridge_.getPrefString("stage_records", "");
    {
        std::stringstream ss(recSaved);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            int id = 0;
            int bestScore = 0;
            int bestStars = 0;
            if (std::sscanf(tok.c_str(), "%d:%d:%d", &id, &bestScore, &bestStars) == 3 &&
                id >= 1 && id <= totalStages_) {
                StageRecord rec;
                rec.bestScore = std::max(0, bestScore);
                rec.bestStars = clampVal(bestStars, 0, 3);
                stageRecords_[id] = rec;
                completedLevels_.insert(id);
                if (id + 1 <= totalStages_) {
                    highestUnlockedLevel_ = std::max(highestUnlockedLevel_, id + 1);
                }
            }
        }
    }

    recomputeTotalStars();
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

    std::string recCsv;
    for (auto it = stageRecords_.begin(); it != stageRecords_.end(); ++it) {
        if (it->second.bestScore <= 0 && it->second.bestStars <= 0) continue;
        if (!recCsv.empty()) recCsv += ',';
        recCsv += std::to_string(it->first) + ":" +
                  std::to_string(it->second.bestScore) + ":" +
                  std::to_string(it->second.bestStars);
    }
    bridge_.setPrefString("stage_records", recCsv);
}

void AxolotlApp::saveCharges() {
    const PowerUpCharges& c = sim_.powerUpCharges();
    bridge_.setPrefInt("chg_add_tray", c.addTray);
    bridge_.setPrefInt("chg_hand", c.hand);
    bridge_.setPrefInt("chg_shuffle", c.shuffle);
    bridge_.setPrefInt("chg_blast", c.superShooter);
}

void AxolotlApp::savePreferences() {
    bridge_.setPrefBool("sound_enabled", audio_.isEnabled());
    bridge_.setPrefBool("colorblind", colorblindMode_);
    bridge_.setPrefBool("fast_speed", speedMultiplier_ > 1.5f);
    bridge_.setPrefBool("show_fps", showFps_);
}

std::string AxolotlApp::getProgressSummaryText() const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "Cleared %d/%d  \xE2\x80\xA2  Stars %d  \xE2\x80\xA2  Lv %d",
                  static_cast<int>(completedLevels_.size()), totalStages_, totalEarnedStars_, highestUnlockedLevel_);
    return std::string(buf);
}

std::string AxolotlApp::exportSaveBackupJson() const {
    SaveBackupData data;
    data.schemaVersion = 1;
    data.highestUnlockedLevel = highestUnlockedLevel_;
    data.currentStageId = selectedHomeLevel_;
    data.completedLevels = completedLevels_;
    data.stageRecords = stageRecords_;
    data.boosters = sim_.powerUpCharges();
    data.soundEnabled = audio_.isEnabled();
    data.colorblindMode = colorblindMode_;
    data.fastSpeed = (speedMultiplier_ > 1.5f);
    data.showFps = showFps_;
    return LevelLoader::serializeSaveBackupJson(data);
}

bool AxolotlApp::importSaveBackupJson(const std::string& jsonText) {
    SaveBackupData parsed;
    if (!LevelLoader::parseSaveBackupJson(jsonText, totalStages_, parsed)) {
        return false;
    }

    highestUnlockedLevel_ = clampVal(parsed.highestUnlockedLevel, 1, totalStages_);
    completedLevels_.clear();
    for (int id : parsed.completedLevels) {
        if (id >= 1 && id <= totalStages_) {
            completedLevels_.insert(id);
            if (id + 1 <= totalStages_) {
                highestUnlockedLevel_ = std::max(highestUnlockedLevel_, id + 1);
            }
        }
    }

    stageRecords_.clear();
    for (const auto& kv : parsed.stageRecords) {
        if (kv.first >= 1 && kv.first <= totalStages_) {
            stageRecords_[kv.first] = kv.second;
            completedLevels_.insert(kv.first);
            if (kv.first + 1 <= totalStages_) {
                highestUnlockedLevel_ = std::max(highestUnlockedLevel_, kv.first + 1);
            }
        }
    }

    recomputeTotalStars();
    selectedHomeLevel_ = clampVal(parsed.currentStageId, 1, highestUnlockedLevel_);

    sim_.setPowerUpCharges(parsed.boosters);
    audio_.setEnabled(parsed.soundEnabled);
    colorblindMode_ = parsed.colorblindMode;
    speedMultiplier_ = parsed.fastSpeed ? 2.0f : 1.0f;
    showFps_ = parsed.showFps;

    saveProgression();
    saveCharges();
    savePreferences();
    scrollHomeToLevel(selectedHomeLevel_);
    if (screenMode_ == ScreenMode::HOME) {
        loadStage(selectedHomeLevel_);
    }
    return true;
}

void AxolotlApp::openSaveModal() {
    screenMode_ = ScreenMode::HOME;
    saveModalOpen_ = true;
    saveStatusMsg_.clear();
    saveStatusTimer_ = 0.0f;
}

void AxolotlApp::onSaveExportCompleted(bool success) {
    if (success) {
        saveStatusSuccess_ = true;
        saveStatusMsg_ = "BACKUP EXPORTED!";
        saveStatusTimer_ = 4.0f;
        audio_.playButton();
    } else {
        saveStatusSuccess_ = false;
        saveStatusMsg_ = "EXPORT CANCELLED";
        saveStatusTimer_ = 3.0f;
    }
}

bool AxolotlApp::onSaveImportCompleted(bool success, const std::string& jsonText) {
    if (!success || jsonText.empty()) {
        saveStatusSuccess_ = false;
        saveStatusMsg_ = "IMPORT CANCELLED";
        saveStatusTimer_ = 3.0f;
        return false;
    }
    if (importSaveBackupJson(jsonText)) {
        saveStatusSuccess_ = true;
        saveStatusMsg_ = "SAVE RESTORED!";
        saveStatusTimer_ = 4.5f;
        audio_.playVictory();
        bridge_.triggerHapticTick();
        return true;
    } else {
        saveStatusSuccess_ = false;
        saveStatusMsg_ = "INVALID SAVE FILE";
        saveStatusTimer_ = 4.0f;
        return false;
    }
}

bool AxolotlApp::rechargeBoostersOnWin(int amount, int cap) {
    PowerUpCharges c = sim_.powerUpCharges();
    int beforeAdd = c.addTray;
    int beforeHand = c.hand;
    int beforeShuf = c.shuffle;
    int beforeBlast = c.superShooter;
    c.addTray = std::min(cap, c.addTray + amount);
    c.hand = std::min(cap, c.hand + amount);
    c.shuffle = std::min(cap, c.shuffle + amount);
    c.superShooter = std::min(cap, c.superShooter + amount);
    sim_.setPowerUpCharges(c);
    saveCharges();
    return (c.addTray > beforeAdd) || (c.hand > beforeHand) ||
           (c.shuffle > beforeShuf) || (c.superShooter > beforeBlast);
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
    sim_.setLandscapeLayout(screenW_ > screenH_);
    selectedHomeLevel_ = clamped;
    winRecordedForStage_ = -1;
    countedTimeSec_ = 0.0f;
    powerUpsUsedThisRun_ = 0;
    retriedThisStage_ = false;
    lastWinBreakdown_ = StageScoreBreakdown{};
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

int AxolotlApp::homeMaxDisplayedLevel() const {
    int target = std::max(18, highestUnlockedLevel_ + 11);
    int roundedRows = (target + kHomeGridCols - 1) / kHomeGridCols;
    return std::min(totalStages_, roundedRows * kHomeGridCols);
}

void AxolotlApp::computeHomeGridMetrics(float& outStartX, float& outCellW, float& outCellH,
                                        float& outColGap, float& outRowStep, float& outTopPad) const {
    float wf = std::max(320.0f, static_cast<float>(screenW_));
    float hf = std::max(320.0f, static_cast<float>(screenH_));
    float sbReserve = std::max(12.0f, homePathArea_.w * 0.042f);
    float gridW = std::max(180.0f, homePathArea_.w - sbReserve);
    outColGap = gridW * 0.036f;
    outCellW = (gridW - outColGap * static_cast<float>(kHomeGridCols - 1)) / static_cast<float>(kHomeGridCols);
    float maxCellH = (wf > hf) ? (hf * 0.22f) : (hf * 0.145f);
    outCellH = std::min(outCellW * 0.96f, maxCellH);
    outStartX = homePathArea_.x;
    outTopPad = hf * 0.012f;
    outRowStep = outCellH + hf * 0.016f;
}

RectF AxolotlApp::homeGridCellRect(int levelId) const {
    float startX = 0.0f, cellW = 0.0f, cellH = 0.0f, colGap = 0.0f, rowStep = 0.0f, topPad = 0.0f;
    computeHomeGridMetrics(startX, cellW, cellH, colGap, rowStep, topPad);
    int idx = std::max(0, levelId - 1);
    int row = idx / kHomeGridCols;
    int col = idx % kHomeGridCols;
    float x = startX + static_cast<float>(col) * (cellW + colGap);
    float topOfArea = homePathArea_.y + homePathArea_.h;
    float cellTopY = topOfArea - topPad - static_cast<float>(row) * rowStep + homeScrollY_;
    return RectF(x, cellTopY - cellH, cellW, cellH);
}

void AxolotlApp::scrollHomeToLevel(int levelId) {
    float startX = 0.0f, cellW = 0.0f, cellH = 0.0f, colGap = 0.0f, rowStep = 0.0f, topPad = 0.0f;
    computeHomeGridMetrics(startX, cellW, cellH, colGap, rowStep, topPad);
    (void)startX;
    (void)cellW;
    (void)colGap;
    int maxLv = homeMaxDisplayedLevel();
    int totalRows = (maxLv + kHomeGridCols - 1) / kHomeGridCols;
    float contentH = topPad * 2.0f + static_cast<float>(std::max(1, totalRows)) * rowStep - (rowStep - cellH);
    homeMaxScrollY_ = std::max(0.0f, contentH - homePathArea_.h);
    int targetRow = (clampVal(levelId, 1, maxLv) - 1) / kHomeGridCols;
    float rowCenterFromTop = topPad + static_cast<float>(targetRow) * rowStep + cellH * 0.5f;
    homeScrollY_ = clampf(rowCenterFromTop - homePathArea_.h * 0.45f, 0.0f, homeMaxScrollY_);
}

float AxolotlApp::computeUiScale(float wf, float hf) const {
    float refW = (wf > hf) ? std::min(wf, std::max(hf * 0.92f, 440.0f)) : wf;
    float minScale = (wf > hf) ? 0.95f : 1.05f;
    return clampf(refW / 460.0f, minScale, 2.8f);
}

void AxolotlApp::computeUiBounds(float wf, float hf, float& outX, float& outW) const {
    if (wf > hf) {
        outW = std::min(wf, std::max(540.0f, hf * 1.18f));
        outX = (wf - outW) * 0.5f;
    } else {
        outX = 0.0f;
        outW = wf;
    }
}

void AxolotlApp::computeHomeBounds(float wf, float hf, float& outX, float& outW) const {
    if (wf > hf) {
        outW = std::min(wf, std::max(460.0f, hf * 0.96f));
        outX = (wf - outW) * 0.5f;
    } else {
        outX = 0.0f;
        outW = wf;
    }
}

void AxolotlApp::computeModalBounds(float wf, float hf, float& outX, float& outW) const {
    if (wf > hf) {
        outW = std::min(wf * 0.92f, std::max(440.0f, hf * 0.88f));
        outX = (wf - outW) * 0.5f;
    } else {
        outX = 0.0f;
        outW = wf;
    }
}

void AxolotlApp::layoutButtons(int w, int h) {
    float wf = static_cast<float>(w);
    float hf = static_cast<float>(h);
    bool isLand = (wf > hf);

    float uiX = 0.0f, uiW = wf;
    computeUiBounds(wf, hf, uiX, uiW);

    float homeX = 0.0f, homeW = wf;
    computeHomeBounds(wf, hf, homeX, homeW);

    float modalX = 0.0f, modalW = wf;
    computeModalBounds(wf, hf, modalX, modalW);

    float pad = uiW * 0.024f;
    float homePad = homeW * 0.024f;
    float topBtnH = isLand ? clampf(hf * 0.068f, 34.0f, 68.0f) : (hf * 0.052f);
    float sqSize = std::min(uiW * 0.102f, topBtnH * 1.10f);
    float topY = hf - std::min(pad, hf * 0.024f) - topBtnH;
    float homeSq = std::min(homeW * 0.108f, isLand ? clampf(hf * 0.076f, 36.0f, 70.0f) : topBtnH * 1.10f);
    float homeTopPad = std::min(homePad, hf * 0.024f);

    // Home screen controls (centered within homeX..homeX+homeW)
    btnHomeFps_.set(homeX + homePad, hf - homeTopPad - homeSq, homeSq, homeSq);
    btnHomeSound_.set(homeX + homeW - homePad - homeSq, hf - homeTopPad - homeSq, homeSq, homeSq);
    btnHomeSave_.set(btnHomeSound_.x - homePad * 0.65f - homeSq, hf - homeTopPad - homeSq, homeSq, homeSq);

    float playW = homeW * 0.68f;
    float playH = isLand ? clampf(hf * 0.095f, 40.0f, 78.0f) : (hf * 0.078f);
    btnHomePlay_.set(homeX + (homeW - playW) * 0.5f, homeTopPad * 1.25f, playW, playH);

    float ribH = isLand ? clampf(hf * 0.095f, 40.0f, 84.0f) : (hf * 0.080f);
    float ribY = hf - ribH - hf * 0.018f;
    float pathTop = ribY - hf * 0.044f;
    float pathBot = btnHomePlay_.y + btnHomePlay_.h + homeTopPad * 1.25f;
    homePathArea_.set(homeX + homeW * 0.04f, pathBot, homeW * 0.92f, std::max(100.0f, pathTop - pathBot));

    // Save Backup / Restore modal geometry
    float smW = modalW * 0.88f;
    float smH = isLand ? clampf(hf * 0.70f, 280.0f, 560.0f) : (hf * 0.52f);
    float smX = modalX + (modalW - smW) * 0.5f;
    float smY = (hf - smH) * 0.46f;
    saveModalPanel_.set(smX, smY, smW, smH);
    float smBtnW = smW * 0.82f;
    float smBtnX = smX + (smW - smBtnW) * 0.5f;
    float smBtnH = smH * 0.132f;
    btnSaveExport_.set(smBtnX, smY + smH * 0.36f, smBtnW, smBtnH);
    btnSaveImport_.set(smBtnX, smY + smH * 0.19f, smBtnW, smBtnH);
    float smCloseW = smW * 0.50f;
    btnSaveClose_.set(smX + (smW - smCloseW) * 0.5f, smY + smH * 0.042f, smCloseW, smH * 0.112f);

    // Gameplay top HUD (bounded within uiX..uiX+uiW)
    float speedW = uiW * 0.135f;
    float cbW = uiW * 0.125f;
    btnHome_.set(uiX + pad, topY, sqSize, topBtnH);
    btnSpeed_.set(uiX + pad * 1.5f + sqSize, topY, speedW, topBtnH);
    btnSound_.set(uiX + uiW - pad - sqSize, topY, sqSize, topBtnH);
    btnColorblind_.set(uiX + uiW - pad * 1.5f - sqSize - cbW, topY, cbW, topBtnH);

    // Bottom Power-Ups Dock (bounded within uiX..uiX+uiW)
    float botH = isLand ? clampf(hf * 0.082f, 40.0f, 74.0f) : (hf * 0.066f);
    float botY = std::min(pad * 0.9f, hf * 0.020f);
    float btnW = (uiW - pad * 5.0f) / 4.0f;
    btnAddTray_.set(uiX + pad, botY, btnW, botH);
    btnHand_.set(uiX + pad * 2.0f + btnW, botY, btnW, botH);
    btnShuffle_.set(uiX + pad * 3.0f + btnW * 2.0f, botY, btnW, botH);
    btnSuperShooter_.set(uiX + pad * 4.0f + btnW * 3.0f, botY, btnW, botH);

    // Win / Fail modal buttons
    float winModalW = modalW * 0.88f;
    float winModalH = isLand ? clampf(hf * 0.72f, 290.0f, 580.0f) : (hf * 0.51f);
    float winModalX = modalX + (modalW - winModalW) * 0.5f;
    float winModalY = (hf - winModalH) * 0.46f;
    float priW = winModalW * 0.75f;
    btnModalPrimary_.set(winModalX + (winModalW - priW) * 0.5f, winModalY + winModalH * 0.185f, priW, winModalH * 0.135f);
    float secW = winModalW * 0.48f;
    btnModalSecondary_.set(winModalX + (winModalW - secW) * 0.5f, winModalY + winModalH * 0.042f, secW, winModalH * 0.112f);
}

int AxolotlApp::detectButtonId(float x, float uiY) const {
    if (screenMode_ == ScreenMode::HOME) {
        if (saveModalOpen_) {
            if (btnSaveExport_.contains(x, uiY)) return 12;
            if (btnSaveImport_.contains(x, uiY)) return 13;
            if (btnSaveClose_.contains(x, uiY)) return 14;
            return 0;
        }
        if (btnHomePlay_.contains(x, uiY)) return 1;
        if (btnHomeSound_.contains(x, uiY)) return 2;
        if (btnHomeFps_.contains(x, uiY)) return 8;
        if (btnHomeSave_.contains(x, uiY)) return 9;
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

    if (screenMode_ == ScreenMode::HOME && !saveModalOpen_ && homePathArea_.contains(screenXPx, uiY)) {
        homeScrollY_ = clampf(homeScrollY_ + dy, 0.0f, homeMaxScrollY_);
        homeVelocityY_ = (dy / std::max(0.008f, lastFrameDt_)) * 0.35f;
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

void AxolotlApp::onScroll(float deltaY) {
    if (screenMode_ == ScreenMode::HOME && !saveModalOpen_) {
        homeScrollY_ = clampf(homeScrollY_ + deltaY, 0.0f, homeMaxScrollY_);
        homeVelocityY_ = 0.0f;
    }
}

void AxolotlApp::handleHomeTap(float x, float uiY) {
    if (saveModalOpen_) {
        if (btnSaveExport_.contains(x, uiY)) {
            audio_.playButton();
            bridge_.triggerHapticTick();
            std::string json = exportSaveBackupJson();
            if (!bridge_.requestSaveExport("axolotl-flow-save.json", json)) {
                saveStatusSuccess_ = false;
                saveStatusMsg_ = "EXPORT NOT AVAILABLE";
                saveStatusTimer_ = 3.0f;
            }
            return;
        }
        if (btnSaveImport_.contains(x, uiY)) {
            audio_.playButton();
            bridge_.triggerHapticTick();
            if (!bridge_.requestSaveImport()) {
                saveStatusSuccess_ = false;
                saveStatusMsg_ = "IMPORT NOT AVAILABLE";
                saveStatusTimer_ = 3.0f;
            }
            return;
        }
        if (btnSaveClose_.contains(x, uiY) || !saveModalPanel_.contains(x, uiY)) {
            audio_.playButton();
            saveModalOpen_ = false;
            bridge_.triggerHapticTick();
        }
        return;
    }

    if (btnHomeFps_.contains(x, uiY)) {
        showFps_ = !showFps_;
        bridge_.setPrefBool("show_fps", showFps_);
        audio_.playButton();
        bridge_.triggerHapticTick();
        return;
    }

    if (btnHomeSave_.contains(x, uiY)) {
        audio_.playButton();
        openSaveModal();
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
        float startX = 0.0f, cellW = 0.0f, cellH = 0.0f, colGap = 0.0f, rowStep = 0.0f, topPad = 0.0f;
        computeHomeGridMetrics(startX, cellW, cellH, colGap, rowStep, topPad);
        (void)startX;
        (void)cellW;
        (void)colGap;
        int maxLv = homeMaxDisplayedLevel();
        int totalRows = (maxLv + kHomeGridCols - 1) / kHomeGridCols;
        int firstRow = std::max(0, static_cast<int>(std::floor((homeScrollY_ - topPad - cellH) / rowStep)) - 1);
        int lastRow = std::min(totalRows - 1, static_cast<int>(std::ceil((homePathArea_.h + homeScrollY_ - topPad) / rowStep)) + 1);

        for (int r = firstRow; r <= lastRow; ++r) {
            for (int c = 0; c < kHomeGridCols; ++c) {
                int lvl = r * kHomeGridCols + c + 1;
                if (lvl > maxLv) break;
                RectF cell = homeGridCellRect(lvl);
                if (cell.contains(x, uiY)) {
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
}

bool AxolotlApp::pickQueuePodAt(float wx, float wz, int cols, float startX, float spacingX, float frontZ, float rowStepZ,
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
        float rz = frontZ + static_cast<float>(r) * rowStepZ;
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
            ++powerUpsUsedThisRun_;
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
            ++powerUpsUsedThisRun_;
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
            retriedThisStage_ = true;
            countedTimeSec_ = 0.0f;
            powerUpsUsedThisRun_ = 0;
            winRecordedForStage_ = -1;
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
    int cols = clampVal(sim_.colCount(), 1, kMaxQueues);
    float startX = 0.0f, frontZ = 0.0f, spacingX = 0.0f, rowStepZ = 0.0f;
    sim_.getQueueLayout(startX, frontZ, spacingX, rowStepZ);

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
                if (pickQueuePodAt(rayHit.x, rayHit.z, cols, startX, spacingX, frontZ, rowStepZ, pCol, pRow)) {
                    const PodDef& pod = sim_.queues()[pCol][pRow];
                    if (!pod.isQuestion) chosenColor = static_cast<int>(pod.colorId);
                }
            }
        }
        if (chosenColor > 0 && sim_.useSuperShooter(static_cast<uint8_t>(chosenColor))) {
            ++powerUpsUsedThisRun_;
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
            if (pickQueuePodAt(rayHit.x, rayHit.z, cols, startX, spacingX, frontZ, rowStepZ, pCol, pRow)) {
                if (sim_.useHandPick(pCol, pRow)) {
                    ++powerUpsUsedThisRun_;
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

    fpsAccum_ += unclampedDt;
    ++fpsFrames_;
    if (fpsAccum_ >= 0.35f) {
        displayFps_ = static_cast<float>(fpsFrames_) / fpsAccum_;
        displayFrameMs_ = (fpsAccum_ * 1000.0f) / static_cast<float>(fpsFrames_);
        fpsAccum_ = 0.0f;
        fpsFrames_ = 0;
    }

    if (saveStatusTimer_ > 0.0f) {
        saveStatusTimer_ = std::max(0.0f, saveStatusTimer_ - dt);
        if (saveStatusTimer_ <= 0.0f) {
            saveStatusMsg_.clear();
        }
    }

    if (screenMode_ == ScreenMode::HOME) {
        if (!saveModalOpen_ && std::fabs(homeVelocityY_) > 1.0f) {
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

    if (!sim_.isLevelWon() && !sim_.isLevelFailed()) {
        countedTimeSec_ += dt * speedMultiplier_;
    }

    simAccumulator_ += dt * speedMultiplier_;
    while (simAccumulator_ >= fixedStep_) {
        sim_.step(fixedStep_);
        simAccumulator_ -= fixedStep_;
    }

    if (sim_.boardWidth() != lastBoardW_ || sim_.boardDepth() != lastBoardD_) {
        lastBoardW_ = sim_.boardWidth();
        lastBoardD_ = sim_.boardDepth();
        renderer_.updateCameraFraming(sim_, screenW_, screenH_, displayDensity_);
    }

    if (sim_.isLevelWon()) {
        boosterMode_ = BoosterMode::NONE;
        if (winRecordedForStage_ != sim_.currentLevelId()) {
            int lvlId = sim_.currentLevelId();
            winRecordedForStage_ = lvlId;

            StageScoreBreakdown bd = GameSimulation::computeStageScore(
                sim_.totalVoxels(),
                sim_.boardWidth(),
                sim_.boardDepth(),
                countedTimeSec_,
                powerUpsUsedThisRun_,
                retriedThisStage_
            );

            StageRecord& rec = stageRecords_[lvlId];
            bd.isNewBest = (bd.totalScore > rec.bestScore);
            if (bd.totalScore > rec.bestScore) rec.bestScore = bd.totalScore;
            if (bd.earnedStars > rec.bestStars) rec.bestStars = bd.earnedStars;

            completedLevels_.insert(lvlId);
            recomputeTotalStars();
            int unlockedNext = std::min(totalStages_, lvlId + 1);
            highestUnlockedLevel_ = std::max(highestUnlockedLevel_, unlockedNext);
            selectedHomeLevel_ = unlockedNext;
            bd.boostersRecharged = rechargeBoostersOnWin(1, 3);
            lastWinBreakdown_ = bd;
            saveProgression();
        }
    }

    renderer_.syncVoxelMeshIfDirty(sim_);
    sim_.drainSoundEvents(soundEventsScratch_);
    for (size_t i = 0; i < soundEventsScratch_.size(); ++i) {
        audio_.playCue(soundEventsScratch_[i].cue, soundEventsScratch_[i].comboStep, soundEventsScratch_[i].maxBites);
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

void AxolotlApp::renderFpsOverlay(float w, float h, float uiScale, float topAnchorY) {
    if (!showFps_) return;
    char buf[64];
    int fpsInt = static_cast<int>(std::round(displayFps_));
    std::snprintf(buf, sizeof(buf), "%d FPS | %.1fms | %d DC", fpsInt, displayFrameMs_, lastTotalDrawCalls_);

    float uiX = 0.0f, uiW = w;
    if (screenMode_ == ScreenMode::HOME) {
        computeHomeBounds(w, h, uiX, uiW);
    } else {
        computeUiBounds(w, h, uiX, uiW);
    }

    float scale = uiScale * 0.56f;
    float tw = 0.0f, th = 0.0f;
    batch2D_.measureText(buf, scale, tw, th);
    float padX = std::min(uiW * 0.018f, 16.0f);
    float padY = std::min(h * 0.007f, 8.0f);
    float boxW = tw + padX * 2.0f;
    float boxH = th + padY * 2.0f;
    float boxX = uiX + uiW * 0.024f;
    float boxY = topAnchorY - boxH - h * 0.008f;

    batch2D_.drawSolidRect(boxX, boxY, boxW, boxH, Color4(0.05f, 0.08f, 0.20f, 0.78f));
    batch2D_.drawCenteredText(RectF(boxX, boxY, boxW, boxH), buf, scale,
                              (fpsInt >= 50) ? kColFpsOnText : ((fpsInt >= 30) ? kColTagGold : kColSlotWarn));
}

void AxolotlApp::renderHomeScreen() {
    float w = static_cast<float>(screenW_);
    float h = static_cast<float>(screenH_);
    float homeX = 0.0f, homeW = w;
    computeHomeBounds(w, h, homeX, homeW);
    float uiScale = computeUiScale(w, h);
    float cScale = clampf(uiScale * 0.36f, 0.45f, 1.0f);

    batch2D_.begin(screenW_, screenH_);

    // Top Header Ribbon (sized cleanly inside homeX..homeX+homeW)
    float ribW = homeW * 0.46f;
    float ribH = (w > h) ? clampf(h * 0.095f, 40.0f, 84.0f) : (h * 0.080f);
    float ribX = homeX + (homeW - ribW) * 0.5f;
    float ribY = h - ribH - h * 0.018f;
    batch2D_.drawNinePatch(UI_RIBBON, ribX, ribY, ribW, ribH, cScale);
    float fishSize = clampf(ribH * 0.62f, 30.0f, 58.0f);
    float fishY = ribY + ribH * 0.52f;
    float leftFishX = ribX - fishSize * 0.58f;
    float rightFishX = ribX + ribW + fishSize * 0.58f;
    batch2D_.drawIcon(UI_FISH_BLUE, leftFishX, fishY, fishSize, Color4(0.82f, 0.96f, 1.0f, 0.92f));
    batch2D_.drawIcon(UI_FISH_ORANGE, rightFishX, fishY, fishSize, Color4(1.0f, 0.90f, 0.72f, 0.92f));
    batch2D_.drawIcon(UI_BUBBLE, leftFishX - fishSize * 0.18f, fishY + fishSize * 0.30f,
                      fishSize * 0.72f, Color4(0.85f, 0.98f, 1.0f, 0.80f));
    batch2D_.drawIcon(UI_BUBBLE, rightFishX + fishSize * 0.18f, fishY + fishSize * 0.28f,
                      fishSize * 0.72f, Color4(0.85f, 0.98f, 1.0f, 0.80f));
    batch2D_.drawCenteredText(RectF(ribX, ribY + ribH * 0.25f, ribW, ribH * 0.65f),
                              "AXOLOTL FLOW", uiScale * 0.90f, kColWhite);

    std::string summary = getProgressSummaryText();
    batch2D_.drawCenteredText(RectF(homeX, ribY - h * 0.032f, homeW, h * 0.030f),
                              summary.c_str(), uiScale * 0.66f, kColSubText);

    // FPS Counter toggle in top-left
    UiRegionId fpsPatch = (pressedButtonId_ == 8) ? UI_BUTTON_SQUARE_CLICKED
                          : (showFps_ ? UI_BUTTON_SQUARE_HOVER : UI_BUTTON_SQUARE_IDLE);
    batch2D_.drawNinePatch(fpsPatch, btnHomeFps_, cScale, showFps_ ? kColFpsOnTint : kColWhite);
    batch2D_.drawCenteredText(RectF(btnHomeFps_.x, btnHomeFps_.y + btnHomeFps_.h * 0.48f, btnHomeFps_.w, btnHomeFps_.h * 0.44f),
                              "FPS", uiScale * 0.54f, kColWhite);
    batch2D_.drawCenteredText(RectF(btnHomeFps_.x, btnHomeFps_.y + btnHomeFps_.h * 0.08f, btnHomeFps_.w, btnHomeFps_.h * 0.46f),
                              showFps_ ? "ON" : "OFF", uiScale * 0.64f, showFps_ ? kColFpsOnText : kColFpsOffText);

    // Save Backup button in top-right (left of Sound)
    UiRegionId savePatch = (pressedButtonId_ == 9) ? UI_BUTTON_SQUARE_CLICKED
                           : (saveModalOpen_ ? UI_BUTTON_SQUARE_HOVER : UI_BUTTON_SQUARE_IDLE);
    batch2D_.drawNinePatch(savePatch, btnHomeSave_, cScale, kColHandTint);
    batch2D_.drawIcon(UI_ICONS_SETTINGS,
                      btnHomeSave_.x + btnHomeSave_.w * 0.5f,
                      btnHomeSave_.y + btnHomeSave_.h * 0.62f,
                      btnHomeSave_.w * 0.42f);
    batch2D_.drawCenteredText(RectF(btnHomeSave_.x, btnHomeSave_.y + btnHomeSave_.h * 0.06f, btnHomeSave_.w, btnHomeSave_.h * 0.34f),
                              "SAVE", uiScale * 0.46f, kColWhite);

    // Sound button in top-right
    UiRegionId soundPatch = (pressedButtonId_ == 2) ? UI_BUTTON_SQUARE_CLICKED : UI_BUTTON_SQUARE_IDLE;
    batch2D_.drawNinePatch(soundPatch, btnHomeSound_, cScale);
    batch2D_.drawIcon(audio_.isEnabled() ? UI_ICONS_SOUND_ON : UI_ICONS_SOUND_OFF,
                      btnHomeSound_.x + btnHomeSound_.w * 0.5f,
                      btnHomeSound_.y + btnHomeSound_.h * 0.5f,
                      btnHomeSound_.w * 0.54f);

    // Scissored 3-column level select grid viewport
    batch2D_.setScissor(true, homePathArea_.x, homePathArea_.y, homePathArea_.w, homePathArea_.h);

    float startX = 0.0f, cellW = 0.0f, cellH = 0.0f, colGap = 0.0f, rowStep = 0.0f, topPad = 0.0f;
    computeHomeGridMetrics(startX, cellW, cellH, colGap, rowStep, topPad);
    (void)startX;
    (void)colGap;
    int maxLv = homeMaxDisplayedLevel();
    int totalRows = (maxLv + kHomeGridCols - 1) / kHomeGridCols;

    int firstRow = std::max(0, static_cast<int>(std::floor((homeScrollY_ - topPad - cellH) / rowStep)) - 1);
    int lastRow = std::min(totalRows - 1, static_cast<int>(std::ceil((homePathArea_.h + homeScrollY_ - topPad) / rowStep)) + 1);

    for (int r = firstRow; r <= lastRow; ++r) {
        for (int c = 0; c < kHomeGridCols; ++c) {
            int lvl = r * kHomeGridCols + c + 1;
            if (lvl > maxLv) break;

            RectF cell = homeGridCellRect(lvl);
            bool isCompleted = (completedLevels_.find(lvl) != completedLevels_.end());
            bool isUnlocked = (lvl <= highestUnlockedLevel_);
            bool isSelected = (lvl == selectedHomeLevel_);
            StageRecord rec = stageRecordFor(lvl);
            int stars = isCompleted ? clampVal((rec.bestStars > 0) ? rec.bestStars : 1, 1, 3) : 0;

            UiRegionId cardPatch = isSelected ? UI_BUTTON_SQUARE_HOVER
                                              : (isUnlocked ? UI_BUTTON_SQUARE_IDLE : UI_ICON_PANEL_SMALL);
            Color4 cardTint = isSelected ? kColNodeSel
                              : (isCompleted ? kColNodeComp : (isUnlocked ? kColNodeUnlocked : kColNodeLock));
            batch2D_.drawNinePatch(cardPatch, cell, cScale, cardTint);

            char lvlBuf[16];
            std::snprintf(lvlBuf, sizeof(lvlBuf), "%d", lvl);
            batch2D_.drawCenteredText(
                RectF(cell.x, cell.y + cell.h * 0.56f, cell.w, cell.h * 0.34f),
                lvlBuf,
                uiScale * (isSelected ? 0.96f : 0.88f),
                isUnlocked ? kColWhite : kColNodeLockText);

            if (isCompleted) {
                float starSz = std::min(cell.w * 0.21f, cell.h * 0.28f);
                float starGap = starSz * 1.05f;
                float starCy = cell.y + cell.h * 0.43f;
                float cx = cell.x + cell.w * 0.5f;
                for (int s = 1; s <= 3; ++s) {
                    float sx = cx + static_cast<float>(s - 2) * starGap;
                    float sy = (s == 2) ? (starCy + starSz * 0.14f) : starCy;
                    float sz = (s == 2) ? (starSz * 1.12f) : starSz;
                    if (s <= stars) {
                        batch2D_.drawIcon(UI_STAR_FILLED, sx, sy, sz);
                    } else {
                        batch2D_.drawIcon(UI_STAR_EMPTY, sx, sy, sz * 0.94f, kColStarLock);
                    }
                }

                char scoreBuf[24];
                if (rec.bestScore > 0) {
                    formatScore(rec.bestScore, scoreBuf, sizeof(scoreBuf));
                } else {
                    std::snprintf(scoreBuf, sizeof(scoreBuf), "CLEARED");
                }
                batch2D_.drawCenteredText(
                    RectF(cell.x + cell.w * 0.04f, cell.y + cell.h * 0.10f, cell.w * 0.92f, cell.h * 0.22f),
                    scoreBuf,
                    uiScale * 0.54f,
                    (isSelected || stars == 3) ? kColTagGold : kColWhite);
            } else if (isUnlocked) {
                const char* midTag = (lvl == highestUnlockedLevel_) ? "CURRENT" : "OPEN";
                batch2D_.drawCenteredText(
                    RectF(cell.x, cell.y + cell.h * 0.31f, cell.w, cell.h * 0.22f),
                    midTag,
                    uiScale * 0.52f,
                    isSelected ? kColTagGold : kColSubText);
                if (isSelected) {
                    batch2D_.drawCenteredText(
                        RectF(cell.x, cell.y + cell.h * 0.10f, cell.w, cell.h * 0.20f),
                        "SELECTED",
                        uiScale * 0.48f,
                        kColTagGold);
                }
            } else {
                batch2D_.drawIcon(UI_STAR_EMPTY, cell.x + cell.w * 0.5f, cell.y + cell.h * 0.42f,
                                  cell.w * 0.20f, kColStarLock);
                batch2D_.drawCenteredText(
                    RectF(cell.x, cell.y + cell.h * 0.10f, cell.w, cell.h * 0.20f),
                    "LOCKED",
                    uiScale * 0.46f,
                    kColNodeLockText);
            }
        }
    }

    if (homeMaxScrollY_ > 20.0f) {
        float sbW = std::min(homeW * 0.028f, 14.0f);
        float sbX = homePathArea_.x + homePathArea_.w - sbW;
        batch2D_.drawNinePatch(UI_SCROLLBAR_VERTICAL, sbX, homePathArea_.y + 8.0f, sbW, homePathArea_.h - 16.0f, cScale * 0.7f);
        float frac = clampf(homeScrollY_ / homeMaxScrollY_, 0.0f, 1.0f);
        float thumbH = std::max(sbW * 1.8f, homePathArea_.h * 0.12f);
        float trackSpan = std::max(1.0f, homePathArea_.h - 16.0f - thumbH);
        float thumbY = (homePathArea_.y + homePathArea_.h - 8.0f - thumbH) - frac * trackSpan;
        batch2D_.drawNinePatch(UI_SCROLLBAR_SLIDER, sbX, thumbY, sbW, thumbH, cScale * 0.7f);
    }

    batch2D_.setScissor(false);

    // Bottom prominent PLAY footer
    float footerTop = btnHomePlay_.y + btnHomePlay_.h + h * 0.016f;
    float footerX = (w > h) ? (homeX - homeW * 0.02f) : (-w * 0.04f);
    float footerW = (w > h) ? (homeW * 1.04f) : (w * 1.08f);
    batch2D_.drawNinePatch(UI_POP_UP_WINDOW, footerX, -h * 0.03f, footerW, footerTop + h * 0.03f,
                           cScale, kColHomeFooter);

    float seaweedSize = clampf(std::min(h * 0.085f, homeW * 0.09f), 32.0f, 68.0f);
    float playCenterY = btnHomePlay_.y + btnHomePlay_.h * 0.50f;
    batch2D_.drawIcon(UI_SEAWEED_GREEN, homeX + homeW * 0.06f, playCenterY, seaweedSize,
                      Color4(0.86f, 1.0f, 0.92f, 0.90f));
    batch2D_.drawIcon(UI_SEAWEED_GREEN, homeX + homeW * 0.94f, playCenterY, seaweedSize,
                      Color4(0.86f, 1.0f, 0.92f, 0.90f));

    UiRegionId playPatch = (pressedButtonId_ == 1) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE;
    batch2D_.drawNinePatch(playPatch, btnHomePlay_, cScale, kColPlayTint);
    batch2D_.drawIcon(UI_ICONS_PLAY,
                      btnHomePlay_.x + btnHomePlay_.w * 0.16f,
                      btnHomePlay_.y + btnHomePlay_.h * 0.52f,
                      btnHomePlay_.h * 0.56f);
    char playBuf[32];
    std::snprintf(playBuf, sizeof(playBuf), "PLAY LEVEL %d", selectedHomeLevel_);
    batch2D_.drawCenteredText(
        RectF(btnHomePlay_.x + btnHomePlay_.w * 0.14f, btnHomePlay_.y, btnHomePlay_.w * 0.78f, btnHomePlay_.h),
        playBuf, uiScale * 1.08f, kColWhite);

    if (saveModalOpen_) {
        renderSaveModal(w, h, uiScale, cScale);
    }

    renderFpsOverlay(w, h, uiScale, btnHomeFps_.y);
    batch2D_.end();
}

void AxolotlApp::renderSaveModal(float w, float h, float uiScale, float cScale) {
    batch2D_.flush();
    batch2D_.drawSolidRect(0.0f, 0.0f, w, h, kColModalScrim);
    batch2D_.drawNinePatch(UI_POP_UP_WINDOW, saveModalPanel_, cScale);

    float smX = saveModalPanel_.x;
    float smY = saveModalPanel_.y;
    float smW = saveModalPanel_.w;
    float smH = saveModalPanel_.h;

    float ribW = smW * 0.82f;
    float ribH = smH * 0.145f;
    float ribX = smX + (smW - ribW) * 0.5f;
    float ribY = smY + smH - ribH * 0.55f;
    batch2D_.drawNinePatch(UI_RIBBON, ribX, ribY, ribW, ribH, cScale);
    batch2D_.drawCenteredText(RectF(ribX, ribY + ribH * 0.22f, ribW, ribH * 0.68f),
                              "SAVE DATA", uiScale * 1.02f, kColWhite);

    std::string summary = getProgressSummaryText();
    batch2D_.drawCenteredText(
        RectF(smX + smW * 0.05f, smY + smH * 0.71f, smW * 0.90f, smH * 0.08f),
        summary.c_str(), uiScale * 0.74f, kColTagGold);

    batch2D_.drawCenteredText(
        RectF(smX + smW * 0.06f, smY + smH * 0.61f, smW * 0.88f, smH * 0.09f),
        "Portable .json backup works on Web, Android & iOS", uiScale * 0.56f, kColSubText);

    if (!saveStatusMsg_.empty()) {
        batch2D_.drawCenteredText(
            RectF(smX + smW * 0.06f, smY + smH * 0.51f, smW * 0.88f, smH * 0.08f),
            saveStatusMsg_.c_str(), uiScale * 0.70f,
            saveStatusSuccess_ ? kColFpsOnText : kColSlotWarn);
    }

    batch2D_.drawNinePatch((pressedButtonId_ == 12) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE,
                           btnSaveExport_, cScale, kColPlayTint);
    batch2D_.drawIcon(UI_ICONS_TICK,
                      btnSaveExport_.x + btnSaveExport_.w * 0.14f,
                      btnSaveExport_.y + btnSaveExport_.h * 0.52f,
                      btnSaveExport_.h * 0.52f);
    batch2D_.drawCenteredText(
        RectF(btnSaveExport_.x + btnSaveExport_.w * 0.12f, btnSaveExport_.y, btnSaveExport_.w * 0.80f, btnSaveExport_.h),
        "EXPORT BACKUP", uiScale * 0.88f, kColWhite);

    batch2D_.drawNinePatch((pressedButtonId_ == 13) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE,
                           btnSaveImport_, cScale, kColHandTint);
    batch2D_.drawIcon(UI_ICONS_RESTART,
                      btnSaveImport_.x + btnSaveImport_.w * 0.14f,
                      btnSaveImport_.y + btnSaveImport_.h * 0.52f,
                      btnSaveImport_.h * 0.52f);
    batch2D_.drawCenteredText(
        RectF(btnSaveImport_.x + btnSaveImport_.w * 0.12f, btnSaveImport_.y, btnSaveImport_.w * 0.80f, btnSaveImport_.h),
        "IMPORT BACKUP", uiScale * 0.88f, kColWhite);

    batch2D_.drawNinePatch((pressedButtonId_ == 14) ? UI_BUTTON_WIDE_CLICKED : UI_BUTTON_WIDE_IDLE,
                           btnSaveClose_, cScale);
    batch2D_.drawIcon(UI_ICONS_CROSS,
                      btnSaveClose_.x + btnSaveClose_.w * 0.18f,
                      btnSaveClose_.y + btnSaveClose_.h * 0.52f,
                      btnSaveClose_.h * 0.52f);
    batch2D_.drawCenteredText(
        RectF(btnSaveClose_.x + btnSaveClose_.w * 0.16f, btnSaveClose_.y, btnSaveClose_.w * 0.78f, btnSaveClose_.h),
        "CLOSE", uiScale * 0.82f, kColWhite);
}

void AxolotlApp::renderGameplayHud() {
    float w = static_cast<float>(screenW_);
    float h = static_cast<float>(screenH_);
    float uiX = 0.0f, uiW = w;
    computeUiBounds(w, h, uiX, uiW);
    float uiScale = computeUiScale(w, h);
    float cScale = clampf(uiScale * 0.34f, 0.42f, 0.95f);

    int totalV = std::max(1, sim_.totalVoxels());
    int clearedV = clampVal(totalV - sim_.aliveVoxels(), 0, totalV);
    float progressFrac = static_cast<float>(clearedV) / static_cast<float>(totalV);
    int progressPct = clampVal(static_cast<int>(progressFrac * 100.0f), 0, 100);

    float barW = uiW * 0.34f;
    float barH = (w > h) ? clampf(h * 0.028f, 12.0f, 26.0f) : (h * 0.022f);
    float barX = uiX + (uiW - barW) * 0.5f;
    float barY = btnSpeed_.y - barH * 0.25f;
    float footerH = btnAddTray_.y * 2.0f + btnAddTray_.h;

    batch2D_.begin(screenW_, screenH_);

    // Lower sky-blue dock background (centered within UI bounds on landscape/ultrawide)
    float dockBgX = (w > h) ? (uiX - uiW * 0.015f) : (-w * 0.03f);
    float dockBgW = (w > h) ? (uiW * 1.03f) : (w * 1.06f);
    batch2D_.drawNinePatch(UI_POP_UP_WINDOW, dockBgX, -h * 0.02f, dockBgW, footerH + h * 0.025f,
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
    char titleBuf[32];
    std::snprintf(titleBuf, sizeof(titleBuf), "Level %d", sim_.currentLevelId());
    float tw = 0.0f, th = 0.0f;
    batch2D_.measureText(titleBuf, uiScale * 1.02f, tw, th);
    batch2D_.drawText(titleBuf, uiX + (uiW - tw) * 0.5f, btnSpeed_.y + btnSpeed_.h * 0.98f, uiScale * 1.02f, kColWhite);

    batch2D_.drawNinePatch(UI_SCROLLBAR_HORIZONTAL, barX, barY, barW, barH, cScale * 0.6f);
    if (progressFrac > 0.005f) {
        float fillPad = barH * 0.18f;
        float fillW = std::max(fillPad * 2.0f, (barW - fillPad * 2.0f) * progressFrac);
        batch2D_.drawSolidRect(barX + fillPad, barY + fillPad, fillW, barH - fillPad * 2.0f, kColBarFill);
    }

    char pctBuf[48];
    if (sim_.totalKeys() > 0) {
        std::snprintf(pctBuf, sizeof(pctBuf), "%d%%   Keys %d/%d", progressPct, sim_.keysCollected(), sim_.totalKeys());
    } else {
        std::snprintf(pctBuf, sizeof(pctBuf), "%d%%", progressPct);
    }
    batch2D_.measureText(pctBuf, uiScale * 0.70f, tw, th);
    batch2D_.drawText(pctBuf, uiX + (uiW - tw) * 0.5f, barY + barH * 0.85f, uiScale * 0.70f, kColWhite);

    // Active lily-pad slots counter
    float halfTrackD = static_cast<float>(sim_.boardDepth()) * 0.5f + 2.0f;
    Vec3 slotProj = renderer_.projectWorldToScreen(Vec3(0.0f, 1.8f, halfTrackD + 1.2f), w, h);
    char slotBuf[32];
    if (slotFullWarnTimer_ > 0.0f) {
        std::snprintf(slotBuf, sizeof(slotBuf), "LILY PADS FULL (%d/%d)", sim_.activeSlotCount(), sim_.dockCapacity());
    } else {
        std::snprintf(slotBuf, sizeof(slotBuf), "%d/%d", sim_.activeSlotCount(), sim_.dockCapacity());
    }
    batch2D_.measureText(slotBuf, uiScale * 0.95f, tw, th);
    batch2D_.drawText(slotBuf, slotProj.x - tw * 0.5f, slotProj.y + th * 0.5f, uiScale * 0.95f,
                      (slotFullWarnTimer_ > 0.0f) ? kColSlotWarn : kColWhite);

    // Floating status badges on active axolotls
    const auto& units = sim_.units();
    for (size_t i = 0; i < units.size(); ++i) {
        const AxolotlUnit& u = units[i];
        if (u.state == UnitState::INACTIVE) continue;
        Vec3 p = renderer_.projectWorldToScreen(Vec3(u.worldX, u.worldY + 2.0f, u.worldZ + 0.6f), w, h);
        bool isMax = (u.state == UnitState::DIVING_TO_HOLE || u.remainingBites <= 0);
        int cid = clampVal(static_cast<int>(u.colorId), 0, kPaletteSize - 1);
        char tagBuf[16];
        if (isMax) {
            std::snprintf(tagBuf, sizeof(tagBuf), "MAX!");
        } else if (colorblindMode_) {
            std::snprintf(tagBuf, sizeof(tagBuf), "%s%d", kColorSymbols[cid], u.remainingBites);
        } else {
            std::snprintf(tagBuf, sizeof(tagBuf), "%d", u.remainingBites);
        }
        batch2D_.measureText(tagBuf, uiScale * 0.86f, tw, th);
        batch2D_.drawText(tagBuf, p.x - tw * 0.5f, p.y + th * 0.5f, uiScale * 0.86f, isMax ? kColUnitMax : kColWhite);
    }

    // Numbered capacity badges on queued axolotls
    int cols = clampVal(sim_.colCount(), 1, kMaxQueues);
    float startX = 0.0f, frontZ = 0.0f, spacingX = 0.0f, rowStepZ = 0.0f;
    sim_.getQueueLayout(startX, frontZ, spacingX, rowStepZ);
    (void)rowStepZ;
    const auto& queues = sim_.queues();
    const auto& stepTimers = sim_.queueStepTimers();
    const auto& stepStartRows = sim_.queueStepStartRows();

    for (int c = 0; c < cols; ++c) {
        const auto& q = queues[c];
        int visible = std::min<int>(static_cast<int>(q.size()), 3);
        for (int r = 0; r < visible; ++r) {
            const PodDef& pod = q[r];
            float podAlpha = renderer_.queuePodAlpha(r, stepTimers[c], stepStartRows[c]);
            if (podAlpha < 0.04f) continue;

            float pz = renderer_.queuePodAnimatedZ(frontZ, r, stepTimers[c], stepStartRows[c]);
            Vec3 p = renderer_.projectWorldToScreen(Vec3(startX + c * spacingX, 1.95f, pz + 0.4f), w, h);
            int cid = clampVal(static_cast<int>(pod.colorId), 0, kPaletteSize - 1);
            char tagBuf[16];
            if (pod.isQuestion) {
                tagBuf[0] = '?';
                tagBuf[1] = '\0';
            } else if (pod.freezeCount > 0) {
                std::snprintf(tagBuf, sizeof(tagBuf), "ICE:%d", pod.freezeCount);
            } else if (pod.chainId > 0) {
                std::snprintf(tagBuf, sizeof(tagBuf), "L:%d", pod.bites);
            } else if (colorblindMode_) {
                std::snprintf(tagBuf, sizeof(tagBuf), "%s%d", kColorSymbols[cid], pod.bites);
            } else {
                std::snprintf(tagBuf, sizeof(tagBuf), "%d", pod.bites);
            }

            bool isFrontOrHand = (r == 0 || boosterMode_ == BoosterMode::HAND_SELECT);
            float tScale = uiScale * (isFrontOrHand ? 0.96f : 0.76f);
            float alpha = (isFrontOrHand ? 1.0f : 0.68f) * podAlpha;
            Color4 col(1.0f, 1.0f, 1.0f, alpha);
            if (pod.freezeCount > 0) col = Color4(0.60f, 0.95f, 1.0f, alpha);
            else if (pod.isQuestion) col = Color4(0.88f, 0.80f, 1.0f, alpha);
            else if (pod.chainId > 0) col = Color4(1.0f, 0.88f, 0.35f, alpha);

            batch2D_.measureText(tagBuf, tScale, tw, th);
            batch2D_.drawText(tagBuf, p.x - tw * 0.5f, p.y + th * 0.5f, tScale, col);
        }
    }

    // Bottom Power-Ups buttons
    const PowerUpCharges& chg = sim_.powerUpCharges();
    drawBoosterButton(btnAddTray_, "+TRAY", chg.addTray, sim_.canUseAddTray(), false, pressedButtonId_ == 20, kColWhite, uiScale, cScale);
    drawBoosterButton(btnHand_, "HAND", chg.hand, sim_.canUseHandPick(), boosterMode_ == BoosterMode::HAND_SELECT, pressedButtonId_ == 21, kColHandTint, uiScale, cScale);
    drawBoosterButton(btnShuffle_, "SHUF", chg.shuffle, sim_.canUseShuffle(), false, pressedButtonId_ == 22, kColShufTint, uiScale, cScale);
    drawBoosterButton(btnSuperShooter_, "BLAST", chg.superShooter, sim_.canUseSuperShooter(), boosterMode_ == BoosterMode::SUPER_SHOOTER_SELECT, pressedButtonId_ == 23, kColBlastTint, uiScale, cScale);

    if (boosterMode_ != BoosterMode::NONE) {
        float bannerH = (w > h) ? clampf(h * 0.056f, 28.0f, 48.0f) : (h * 0.044f);
        RectF banner(uiX + uiW * 0.05f, footerH + h * 0.008f, uiW * 0.90f, bannerH);
        batch2D_.drawNinePatch(UI_ICON_PANEL_SMALL, banner, cScale, kColBannerBg);
        const char* hint = (boosterMode_ == BoosterMode::HAND_SELECT)
            ? "HAND ACTIVE: Tap any queued axolotl (Tap HAND/outside to cancel)"
            : "SUPER BLAST: Tap any color on board or axolotl (Tap outside to cancel)";
        batch2D_.drawCenteredText(banner, hint, uiScale * 0.72f, kColBannerText);
    }

    if (sim_.isLevelWon() || (sim_.isLevelFailed() && boosterMode_ == BoosterMode::NONE)) {
        // Flush base HUD UI + Text before drawing modal scrim and popup on top
        batch2D_.flush();
        batch2D_.drawSolidRect(0.0f, 0.0f, w, h, kColModalScrim);

        float modalX = 0.0f, modalW = w;
        computeModalBounds(w, h, modalX, modalW);
        float winModalW = modalW * 0.88f;
        float winModalH = (w > h) ? clampf(h * 0.72f, 290.0f, 580.0f) : (h * 0.51f);
        float winModalX = modalX + (modalW - winModalW) * 0.5f;
        float winModalY = (h - winModalH) * 0.46f;
        batch2D_.drawNinePatch(UI_POP_UP_WINDOW, RectF(winModalX, winModalY, winModalW, winModalH), cScale);

        float modalRibW = winModalW * 0.84f;
        float modalRibH = winModalH * 0.145f;
        float modalRibX = winModalX + (winModalW - modalRibW) * 0.5f;
        float modalRibY = winModalY + winModalH - modalRibH * 0.55f;
        batch2D_.drawNinePatch(UI_RIBBON, modalRibX, modalRibY, modalRibW, modalRibH, cScale);

        if (sim_.isLevelWon()) {
            char winBuf[40];
            std::snprintf(winBuf, sizeof(winBuf), "LEVEL %d CLEARED!", sim_.currentLevelId());
            batch2D_.drawCenteredText(RectF(modalRibX, modalRibY + modalRibH * 0.22f, modalRibW, modalRibH * 0.68f),
                                      winBuf, uiScale * 1.04f, kColWhite);

            float starSz = std::min(winModalW * 0.12f, winModalH * 0.16f);
            float starY = winModalY + winModalH * 0.745f;
            float starGap = winModalW * 0.18f;
            float starCenterX = winModalX + winModalW * 0.5f;
            int stars = clampVal(lastWinBreakdown_.earnedStars, 1, 3);
            for (int s = 1; s <= 3; ++s) {
                float sx = starCenterX + static_cast<float>(s - 2) * starGap;
                float sy = (s == 2) ? (starY + starSz * 0.12f) : starY;
                float sz = (s == 2) ? (starSz * 1.08f) : (starSz * 0.88f);
                if (s <= stars) {
                    batch2D_.drawIcon(UI_STAR_FILLED, sx, sy, sz);
                } else {
                    batch2D_.drawIcon(UI_STAR_EMPTY, sx, sy, sz * 0.94f, kColStarLock);
                }
            }

            char totalBuf[24], bestBuf[24], scoreLine[64];
            formatScore(lastWinBreakdown_.totalScore, totalBuf, sizeof(totalBuf));
            if (lastWinBreakdown_.isNewBest) {
                std::snprintf(scoreLine, sizeof(scoreLine), "SCORE: %s  (NEW BEST!)", totalBuf);
            } else {
                StageRecord rec = stageRecordFor(sim_.currentLevelId());
                formatScore(rec.bestScore, bestBuf, sizeof(bestBuf));
                std::snprintf(scoreLine, sizeof(scoreLine), "SCORE: %s  (BEST: %s)", totalBuf, bestBuf);
            }
            batch2D_.drawCenteredText(
                RectF(winModalX + winModalW * 0.05f, winModalY + winModalH * 0.575f, winModalW * 0.90f, winModalH * 0.082f),
                scoreLine, uiScale * 0.80f, lastWinBreakdown_.isNewBest ? kColTagGold : kColWhite);

            char baseBuf[24], timeBuf[24], cleanBuf[24], firstBuf[24];
            formatScore(lastWinBreakdown_.baseScore, baseBuf, sizeof(baseBuf));
            formatScore(lastWinBreakdown_.timeBonus, timeBuf, sizeof(timeBuf));
            formatScore(lastWinBreakdown_.noBoosterBonus, cleanBuf, sizeof(cleanBuf));
            formatScore(lastWinBreakdown_.firstTryBonus, firstBuf, sizeof(firstBuf));

            char line1[80], line2[80];
            std::snprintf(line1, sizeof(line1), "Base %s  \xE2\x80\xA2  Time (%ds) +%s",
                          baseBuf, lastWinBreakdown_.countedTimeSec, timeBuf);
            std::snprintf(line2, sizeof(line2), "No-Boost +%s  \xE2\x80\xA2  1st-Try +%s",
                          cleanBuf, firstBuf);

            batch2D_.drawCenteredText(
                RectF(winModalX + winModalW * 0.05f, winModalY + winModalH * 0.495f, winModalW * 0.90f, winModalH * 0.068f),
                line1, uiScale * 0.60f, kColSubText);
            batch2D_.drawCenteredText(
                RectF(winModalX + winModalW * 0.05f, winModalY + winModalH * 0.430f, winModalW * 0.90f, winModalH * 0.068f),
                line2, uiScale * 0.60f, kColSubText);

            const char* refillMsg = lastWinBreakdown_.boostersRecharged
                ? "+1 ALL BOOSTERS RECHARGED!"
                : "ALL BOOSTERS FULL (MAX 3)";
            batch2D_.drawCenteredText(
                RectF(winModalX + winModalW * 0.05f, winModalY + winModalH * 0.345f, winModalW * 0.90f, winModalH * 0.072f),
                refillMsg, uiScale * 0.62f,
                lastWinBreakdown_.boostersRecharged ? kColFpsOnText : kColSubText);

            batch2D_.drawNinePatch((pressedButtonId_ == 10) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE,
                                   btnModalPrimary_, cScale, kColPlayTint);
            batch2D_.drawIcon(UI_ICONS_PLAY,
                              btnModalPrimary_.x + btnModalPrimary_.w * 0.15f,
                              btnModalPrimary_.y + btnModalPrimary_.h * 0.52f,
                              btnModalPrimary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalPrimary_.x + btnModalPrimary_.w * 0.12f, btnModalPrimary_.y, btnModalPrimary_.w * 0.80f, btnModalPrimary_.h),
                "NEXT LEVEL", uiScale * 0.96f, kColWhite);

            batch2D_.drawNinePatch((pressedButtonId_ == 11) ? UI_BUTTON_WIDE_CLICKED : UI_BUTTON_WIDE_IDLE,
                                   btnModalSecondary_, cScale);
            batch2D_.drawIcon(UI_ICONS_HOME,
                              btnModalSecondary_.x + btnModalSecondary_.w * 0.18f,
                              btnModalSecondary_.y + btnModalSecondary_.h * 0.52f,
                              btnModalSecondary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalSecondary_.x + btnModalSecondary_.w * 0.16f, btnModalSecondary_.y, btnModalSecondary_.w * 0.78f, btnModalSecondary_.h),
                "HOME", uiScale * 0.86f, kColWhite);
        } else {
            batch2D_.drawCenteredText(RectF(modalRibX, modalRibY + modalRibH * 0.22f, modalRibW, modalRibH * 0.68f),
                                      "LEVEL FAILED", uiScale * 1.12f, kColWhite);

            batch2D_.drawCenteredText(
                RectF(winModalX + winModalW * 0.07f, winModalY + winModalH * 0.48f, winModalW * 0.86f, winModalH * 0.22f),
                "All lily pads full - Retry or use a Power-Up!",
                uiScale * 0.74f, kColFailBody);

            batch2D_.drawNinePatch((pressedButtonId_ == 10) ? UI_BUTTON_WIDER_CLICKED : UI_BUTTON_WIDER_IDLE,
                                   btnModalPrimary_, cScale, kColRetryTint);
            batch2D_.drawIcon(UI_ICONS_RESTART,
                              btnModalPrimary_.x + btnModalPrimary_.w * 0.15f,
                              btnModalPrimary_.y + btnModalPrimary_.h * 0.52f,
                              btnModalPrimary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalPrimary_.x + btnModalPrimary_.w * 0.12f, btnModalPrimary_.y, btnModalPrimary_.w * 0.80f, btnModalPrimary_.h),
                "RETRY", uiScale * 0.96f, kColWhite);

            batch2D_.drawNinePatch((pressedButtonId_ == 11) ? UI_BUTTON_WIDE_CLICKED : UI_BUTTON_WIDE_IDLE,
                                   btnModalSecondary_, cScale);
            batch2D_.drawIcon(UI_ICONS_HOME,
                              btnModalSecondary_.x + btnModalSecondary_.w * 0.18f,
                              btnModalSecondary_.y + btnModalSecondary_.h * 0.52f,
                              btnModalSecondary_.h * 0.54f);
            batch2D_.drawCenteredText(
                RectF(btnModalSecondary_.x + btnModalSecondary_.w * 0.16f, btnModalSecondary_.y, btnModalSecondary_.w * 0.78f, btnModalSecondary_.h),
                "HOME", uiScale * 0.86f, kColWhite);
        }
    }

    renderFpsOverlay(w, h, uiScale, btnHome_.y);
    batch2D_.end();
}

void AxolotlApp::drawBoosterButton(const RectF& r, const char* label, int charges,
                                   bool enabled, bool activeMode, bool pressed,
                                   const Color4& tintColor, float uiScale, float cScale) {
    UiRegionId patch = pressed ? UI_BUTTON_WIDE_CLICKED
                               : (activeMode ? UI_BUTTON_WIDE_HOVER : UI_BUTTON_WIDE_IDLE);
    Color4 finalTint = activeMode ? kColBoosterActive : (enabled ? tintColor : kColBoosterDisabled);
    batch2D_.drawNinePatch(patch, r, cScale, finalTint);
    Color4 textCol = activeMode ? kColBoosterActiveText : (enabled ? kColWhite : kColBoosterDisText);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s (%d)", label, charges);
    batch2D_.drawCenteredText(r, buf, uiScale * 0.74f, textCol);
}

}  // namespace axolotl
