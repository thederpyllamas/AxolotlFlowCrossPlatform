#pragma once

#include "PlatformBridge.hpp"
#include "../audio/PcmAudioMixer.hpp"
#include "../engine/GameSimulation.hpp"
#include "../engine/LevelLoader.hpp"
#include "../gfx/Renderer3D.hpp"
#include "../gfx/SpriteBatch2D.hpp"
#include "../math/Math3D.hpp"
#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>

namespace axolotl {

class AxolotlApp {
public:
    explicit AxolotlApp(PlatformBridge& bridge);
    ~AxolotlApp();

    bool init(int screenW, int screenH);
    void shutdown();
    void resize(int screenW, int screenH);
    void renderFrame(float rawDt);

    void onTouchDown(float screenXPx, float screenYPxTopDown);
    void onTouchDragged(float screenXPx, float screenYPxTopDown);
    void onTouchUp(float screenXPx, float screenYPxTopDown);
    void onScroll(float deltaY);

    // Called from native audio output thread
    void renderAudioFrames(int16_t* outStereoInterleaved, int frameCount);

    void onPause();
    void onResume();

    // Cross-platform portable JSON Save Backup & Restore
    std::string exportSaveBackupJson() const;
    bool importSaveBackupJson(const std::string& jsonText);
    void onSaveExportCompleted(bool success);
    bool onSaveImportCompleted(bool success, const std::string& jsonText);
    void openSaveModal();
    std::string getProgressSummaryText() const;

private:
    enum class ScreenMode {
        HOME,
        GAMEPLAY
    };

    enum class BoosterMode {
        NONE,
        HAND_SELECT,
        SUPER_SHOOTER_SELECT
    };

    PlatformBridge& bridge_;
    GameSimulation sim_;
    Renderer3D renderer_;
    SpriteBatch2D batch2D_;
    PcmAudioMixer audio_;

    int screenW_ = 720;
    int screenH_ = 1280;
    float displayDensity_ = 1.0f;
    bool initialized_ = false;

    ScreenMode screenMode_ = ScreenMode::HOME;
    BoosterMode boosterMode_ = BoosterMode::NONE;

    float simAccumulator_ = 0.0f;
    float fixedStep_ = 1.0f / 60.0f;
    float speedMultiplier_ = 1.0f;
    int lastBoardW_ = -1;
    int lastBoardD_ = -1;
    int totalStages_ = 944;
    int cachedPackIdx_ = -1;
    std::string cachedPackJson_;

    bool colorblindMode_ = false;
    bool showFps_ = false;

    int highestUnlockedLevel_ = 1;
    int selectedHomeLevel_ = 1;
    std::set<int> completedLevels_;
    std::unordered_map<int, StageRecord> stageRecords_;
    int totalEarnedStars_ = 0;
    int winRecordedForStage_ = -1;

    float countedTimeSec_ = 0.0f;
    int powerUpsUsedThisRun_ = 0;
    bool retriedThisStage_ = false;
    StageScoreBreakdown lastWinBreakdown_{};

    float homeScrollY_ = 0.0f;
    float homeMaxScrollY_ = 0.0f;
    float homeVelocityY_ = 0.0f;
    float touchDownY_ = 0.0f;
    float touchLastY_ = 0.0f;
    float touchDragAccum_ = 0.0f;
    float lastFrameDt_ = 1.0f / 60.0f;
    int pressedButtonId_ = 0;

    int selectedQueueCol_ = -1;
    float selectionFlashTimer_ = 0.0f;
    float slotFullWarnTimer_ = 0.0f;

    // FPS counter metrics
    float fpsAccum_ = 0.0f;
    int fpsFrames_ = 0;
    float displayFps_ = 60.0f;
    float displayFrameMs_ = 16.7f;
    int lastTotalDrawCalls_ = 0;
    int last2dDrawCalls_ = 0;
    std::vector<SoundEvent> soundEventsScratch_;

    // Home UI rects (bottom-up Y pixel coords)
    RectF btnHomeFps_;
    RectF btnHomeSave_;
    RectF btnHomeSound_;
    RectF btnHomePlay_;
    RectF homePathArea_;

    // Home Save Backup / Restore modal
    bool saveModalOpen_ = false;
    bool saveStatusSuccess_ = true;
    float saveStatusTimer_ = 0.0f;
    std::string saveStatusMsg_;
    RectF saveModalPanel_;
    RectF btnSaveExport_;
    RectF btnSaveImport_;
    RectF btnSaveClose_;

    // Gameplay HUD rects
    RectF btnHome_;
    RectF btnSpeed_;
    RectF btnColorblind_;
    RectF btnSound_;

    // Power-up dock
    RectF btnAddTray_;
    RectF btnHand_;
    RectF btnShuffle_;
    RectF btnSuperShooter_;

    // Modals
    RectF btnModalPrimary_;
    RectF btnModalSecondary_;

    void loadProgression();
    void saveProgression();
    void saveCharges();
    void savePreferences();
    bool rechargeBoostersOnWin(int amount = 1, int cap = 3);
    void recomputeTotalStars();
    StageRecord stageRecordFor(int levelId) const;
    bool loadStage(int stageId);
    void updateSimulationTickRate();

    float computeUiScale(float wf, float hf) const;
    void computeUiBounds(float wf, float hf, float& outX, float& outW) const;
    void computeHomeBounds(float wf, float hf, float& outX, float& outW) const;
    void computeModalBounds(float wf, float hf, float& outX, float& outW) const;
    void layoutButtons(int w, int h);
    int detectButtonId(float x, float uiY) const;
    void handleHomeTap(float x, float uiY);
    void handleGameplayTap(float screenX, float screenYTopDown, float uiY);
    bool pickQueuePodAt(float wx, float wz, int cols, float startX, float spacingX, float frontZ, float rowStepZ,
                        int& outCol, int& outRow) const;

    static constexpr int kHomeGridCols = 3;
    void computeHomeGridMetrics(float& outStartX, float& outCellW, float& outCellH,
                                float& outColGap, float& outRowStep, float& outTopPad) const;
    RectF homeGridCellRect(int levelId) const;
    int homeMaxDisplayedLevel() const;
    void scrollHomeToLevel(int levelId);

    void renderHomeScreen();
    void renderSaveModal(float w, float h, float uiScale, float cScale);
    void renderGameplayHud();
    void renderFpsOverlay(float w, float h, float uiScale, float topAnchorY);
    void drawBoosterButton(const RectF& r, const char* label, int charges,
                           bool enabled, bool activeMode, bool pressed,
                           const Color4& tintColor, float uiScale, float cScale);
};

}  // namespace axolotl
