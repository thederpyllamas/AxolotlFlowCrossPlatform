#include "../audio/PcmAudioMixer.hpp"
#include "../engine/GameSimulation.hpp"
#include "../engine/LevelLoader.hpp"
#include "../gfx/AxolotlMeshBuilder.hpp"
#include "../gfx/PngLoader.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace axolotl;

namespace {

std::string readFile(const std::string& path) {
    std::ifstream ifs(path.c_str(), std::ios::binary);
    if (!ifs) return "";
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

bool readFileBytes(const std::string& path, std::vector<uint8_t>& outBytes) {
    std::ifstream ifs(path.c_str(), std::ios::binary);
    if (!ifs) return false;
    ifs.seekg(0, std::ios::end);
    std::streamoff sz = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    if (sz <= 0) return false;
    outBytes.resize(static_cast<size_t>(sz));
    ifs.read(reinterpret_cast<char*>(outBytes.data()), sz);
    return ifs.good();
}

class TestPlatformBridge : public PlatformBridge {
public:
    bool readAsset(const std::string& relativePath, std::vector<uint8_t>& outBytes) override {
        return readFileBytes("android/app/src/main/assets/" + relativePath, outBytes);
    }
    std::string getPrefString(const std::string&, const std::string& defVal) override { return defVal; }
    void setPrefString(const std::string&, const std::string&) override {}
    int getPrefInt(const std::string&, int defVal) override { return defVal; }
    void setPrefInt(const std::string&, int) override {}
    bool getPrefBool(const std::string&, bool defVal) override { return defVal; }
    void setPrefBool(const std::string&, bool) override {}
    void triggerHapticTick() override {}
    float getDisplayRefreshHz() override { return 60.0f; }
    void logInfo(const std::string&) override {}
};

LevelDef makeSimpleLevel() {
    LevelDef def;
    def.id = 1;
    def.width = 4;
    def.depth = 4;
    def.colCount = 2;
    def.rowCount = 1;
    def.hole = HoleDef{0, 0.1f};
    def.picColors.assign(16, -1);
    def.wallMask.assign(16, 0);
    def.keyMask.assign(16, 0);
    def.questionMask.assign(16, 0);

    // 4 perimeter pink (colorId=1) voxels along top row z=0
    for (int x = 0; x < 4; ++x) {
        def.picColors[x] = 1;
    }
    def.queues.resize(2);
    def.queues[0].push_back(PodDef{1, 4, false, 0, 0});
    def.queues[1].push_back(PodDef{2, 2, false, 0, 0});
    return def;
}

void testLevelLoaderOnPack0() {
    std::string manifestText = readFile("android/app/src/main/assets/levels/manifest.json");
    assert(!manifestText.empty());
    std::vector<ManifestEntry> manifest;
    assert(LevelLoader::parseManifestFromJson(manifestText, manifest));
    assert(manifest.size() == 944);

    std::string pack0 = readFile("android/app/src/main/assets/levels/pack_0.json");
    assert(!pack0.empty());
    LevelDef lv1;
    assert(LevelLoader::parseLevelFromPackJson(pack0, 1, lv1));
    assert(lv1.id == 1);
    assert(lv1.width > 0 && lv1.depth > 0);
    assert(lv1.colCount == 5);
    assert(lv1.queues.size() == 5);

    LevelDef lv20;
    assert(LevelLoader::parseLevelFromPackJson(pack0, 20, lv20));
    assert(lv20.id == 20);
    std::cout << "[PASS] testLevelLoaderOnPack0 (944 levels indexed)\n";
}

void testSimpleClearAndHoleDive() {
    GameSimulation sim;
    assert(sim.loadLevel(makeSimpleLevel()));
    assert(sim.aliveVoxels() == 4);
    assert(sim.tapQueueColumn(0));
    for (int i = 0; i < 600 && !sim.isLevelWon(); ++i) {
        sim.step(1.0f / 60.0f);
    }
    assert(sim.isLevelWon());
    assert(sim.aliveVoxels() == 0);
    std::cout << "[PASS] testSimpleClearAndHoleDive\n";
}

void testFreezeAndChainLock() {
    LevelDef def = makeSimpleLevel();
    def.queues[0].clear();
    def.queues[1].clear();
    def.queues[0].push_back(PodDef{1, 2, false, 1, 0});  // frozen=1
    def.queues[1].push_back(PodDef{1, 2, false, 0, 0});  // untethered
    GameSimulation sim;
    assert(sim.loadLevel(def));
    assert(!sim.tapQueueColumn(0));  // blocked by freeze
    assert(sim.tapQueueColumn(1));   // decrements freeze counter on col 0
    assert(sim.queues()[0][0].freezeCount == 0);
    assert(sim.tapQueueColumn(0));   // now unlocked!
    std::cout << "[PASS] testFreezeAndChainLock\n";
}

void testKeyUnlocksWallAndWakesDocked() {
    LevelDef def;
    def.id = 99;
    def.width = 4;
    def.depth = 4;
    def.colCount = 2;
    def.rowCount = 1;
    def.totalKeys = 1;
    def.hole = HoleDef{0, 0.1f};
    def.picColors.assign(16, -1);
    def.wallMask.assign(16, 0);
    def.keyMask.assign(16, 0);
    def.questionMask.assign(16, 0);

    // Key voxel (colorId=1) at exposed perimeter (0,3) -> idx=0, plus colorId=2 at (1,3) -> idx=1,
    // and interior colorId=2 at (1,2) -> idx=5 completely walled by (0,2),(2,2),(1,1),(1,3).
    // Even simpler: wrap (1,1) [idx=9] by walls at (1,0)[13], (1,2)[5], (0,1)[8], (2,1)[10]!
    def.picColors[0] = 1;  def.keyMask[0] = 1;
    def.picColors[1] = 2;
    def.wallMask[13] = 1; def.picColors[13] = 24;
    def.wallMask[5] = 1;  def.picColors[5] = 24;
    def.wallMask[8] = 1;  def.picColors[8] = 24;
    def.wallMask[10] = 1; def.picColors[10] = 24;
    def.picColors[9] = 2;

    def.queues.resize(2);
    def.queues[0].push_back(PodDef{2, 2, false, 0, 0});
    def.queues[1].push_back(PodDef{1, 1, false, 0, 0});

    GameSimulation sim;
    assert(sim.loadLevel(def));
    assert(sim.totalKeys() == 1);
    // Tap color 2 first (eats 1 exposed, then docks with 1 bite remaining)
    assert(sim.tapQueueColumn(0));
    for (int i = 0; i < 240; ++i) sim.step(1.0f / 60.0f);
    assert(sim.tapQueueColumn(1));  // eat key -> unlocks all walls -> wakes docked unit
    for (int i = 0; i < 600 && !sim.isLevelWon(); ++i) sim.step(1.0f / 60.0f);
    assert(sim.isLevelWon());
    std::cout << "[PASS] testKeyUnlocksWallAndWakesDocked\n";
}

void testPowerUpBoosters() {
    LevelDef def = makeSimpleLevel();
    GameSimulation sim;
    assert(sim.loadLevel(def));
    int initialCap = sim.dockCapacity();
    assert(sim.useAddTray());
    assert(sim.dockCapacity() == initialCap + 1);
    assert(sim.useSuperShooter(1));
    for (int i = 0; i < 400 && !sim.isLevelWon(); ++i) sim.step(1.0f / 60.0f);
    assert(sim.isLevelWon());
    std::cout << "[PASS] testPowerUpBoosters\n";
}

void testPngAtlasesAndMeshes() {
    std::vector<uint8_t> uiBytes, fontBytes;
    assert(readFileBytes("android/app/src/main/assets/ui/ui_atlas.png", uiBytes));
    assert(readFileBytes("android/app/src/main/assets/ui/font_atlas.png", fontBytes));

    PngImage uiImg, fontImg;
    assert(decodePngFromMemory(uiBytes.data(), uiBytes.size(), uiImg));
    assert(uiImg.width == 1024 && uiImg.height == 512);
    assert(uiImg.rgba.size() == 1024u * 512u * 4u);

    assert(decodePngFromMemory(fontBytes.data(), fontBytes.size(), fontImg));
    assert(fontImg.width == 512 && fontImg.height == 256);
    assert(fontImg.rgba.size() == 512u * 256u * 4u);

    StaticMeshData mesh;
    AxolotlMeshBuilder::buildMergedTray(mesh, 40.0f, 55.0f);
    assert(!mesh.indices.empty() && mesh.vertices.size() / 7 < 65000);
    AxolotlMeshBuilder::buildHole(mesh);
    assert(!mesh.indices.empty() && mesh.vertices.size() / 7 < 65000);
    AxolotlMeshBuilder::buildLilyPad(mesh);
    assert(!mesh.indices.empty() && mesh.vertices.size() / 7 < 65000);
    for (size_t i = 1; i < mesh.vertices.size(); i += 7) {
        assert(mesh.vertices[i] >= -0.05f && mesh.vertices[i] <= 0.16f);
    }
    AxolotlMeshBuilder::buildAxolotl(mesh);
    constexpr size_t bodyVertexCount = 4500;
    constexpr size_t eyeVertexCount = 288;
    assert(mesh.indices.size() == bodyVertexCount + eyeVertexCount);
    assert(mesh.vertices.size() / 7 == bodyVertexCount + eyeVertexCount);
    float minX = mesh.vertices[0], maxX = mesh.vertices[0];
    float minY = mesh.vertices[1], maxY = mesh.vertices[1];
    float minZ = mesh.vertices[2], maxZ = mesh.vertices[2];
    std::set<uint32_t> faceColors;
    size_t leftGillVertices = 0, rightGillVertices = 0;
    float surfaceArea = 0.0f, surfaceAreaWeightedZ = 0.0f;
    for (size_t i = 0; i < bodyVertexCount * 7; i += 21) {
        float centerX = 0.0f, centerY = 0.0f, centerZ = 0.0f;
        Vec3 trianglePoints[3];
        uint32_t packedColor = 0;
        for (size_t vertex = 0; vertex < 3; ++vertex) {
            const size_t offset = i + vertex * 7;
            minX = std::min(minX, mesh.vertices[offset]);
            maxX = std::max(maxX, mesh.vertices[offset]);
            minY = std::min(minY, mesh.vertices[offset + 1]);
            maxY = std::max(maxY, mesh.vertices[offset + 1]);
            minZ = std::min(minZ, mesh.vertices[offset + 2]);
            maxZ = std::max(maxZ, mesh.vertices[offset + 2]);
            centerX += mesh.vertices[offset];
            centerY += mesh.vertices[offset + 1];
            centerZ += mesh.vertices[offset + 2];
            trianglePoints[vertex] = Vec3(
                mesh.vertices[offset], mesh.vertices[offset + 1], mesh.vertices[offset + 2]);
            uint32_t vertexColor = 0;
            std::memcpy(&vertexColor, &mesh.vertices[offset + 6], sizeof(vertexColor));
            if (vertex == 0) packedColor = vertexColor;
            else assert(vertexColor == packedColor);
        }
        centerX /= 3.0f;
        centerY /= 3.0f;
        centerZ /= 3.0f;
        float triangleArea = Vec3::cross(
            trianglePoints[1] - trianglePoints[0],
            trianglePoints[2] - trianglePoints[0]).length() * 0.5f;
        surfaceArea += triangleArea;
        surfaceAreaWeightedZ += centerZ * triangleArea;
        const uint32_t tintChannel = packedColor >> 24;
        if (tintChannel == 0xFFu) {
            faceColors.insert(packedColor);
        } else {
            assert(tintChannel == 0x80u);
            assert((packedColor & 0x00FFFFFFu) == 0x00FFFFFFu);
            assert(std::abs(centerX) > 0.42f);
            assert(centerY > 0.30f && centerY < 0.88f);
            assert(centerZ > 0.15f);
            if (centerX < 0.0f) leftGillVertices += 3;
            else rightGillVertices += 3;
        }
    }
    assert(minX < -0.85f && maxX > 0.85f);
    assert(minY > 0.0f && minY < 0.1f && maxY > 0.85f && maxY < 1.0f);
    assert(minZ < -2.0f && maxZ > 0.9f && maxZ < 1.1f);
    assert(faceColors.size() > 50);
    assert(leftGillVertices > 300 && rightGillVertices > 300);
    assert(leftGillVertices + rightGillVertices > 900);
    assert(std::abs(surfaceAreaWeightedZ / surfaceArea) < 0.02f);

    size_t leftEyeVertices = 0, rightEyeVertices = 0;
    float leftEyeX = 0.0f, rightEyeX = 0.0f;
    for (size_t i = bodyVertexCount * 7; i < mesh.vertices.size(); i += 7) {
        const float x = mesh.vertices[i];
        const float y = mesh.vertices[i + 1];
        const float z = mesh.vertices[i + 2];
        uint32_t packedColor = 0;
        std::memcpy(&packedColor, &mesh.vertices[i + 6], sizeof(packedColor));
        assert((packedColor >> 24) == 0x00u);
        assert(std::abs(x) > 0.2f && std::abs(x) < 0.4f);
        assert(y > 0.54f && y < 0.70f);
        assert(z > 0.7f && z < 1.0f);
        if (x < 0.0f) {
            ++leftEyeVertices;
            leftEyeX += x;
        } else {
            ++rightEyeVertices;
            rightEyeX += x;
        }
    }
    assert(leftEyeVertices == eyeVertexCount / 2);
    assert(rightEyeVertices == eyeVertexCount / 2);
    assert(std::abs(leftEyeX / static_cast<float>(leftEyeVertices) +
                    rightEyeX / static_cast<float>(rightEyeVertices)) < 0.04f);
    std::cout << "[PASS] testPngAtlasesAndMeshes\n";
}

void testPcmAudioMixer() {
    class NoAssetBridge : public TestPlatformBridge {
    public:
        bool readAsset(const std::string&, std::vector<uint8_t>&) override { return false; }
    };
    NoAssetBridge bridge;
    PcmAudioMixer mixer;
    mixer.init(bridge);
    assert(mixer.isEnabled());

    auto measureCueEnergy = [&](auto triggerFn) {
        triggerFn();
        std::vector<int16_t> buf(4096 * 2, 0);
        mixer.renderStereoFrames(buf.data(), 4096);
        long long e = 0;
        for (size_t i = 0; i < buf.size(); ++i) {
            e += std::abs(static_cast<int>(buf[i]));
        }
        return e;
    };

    long long eBtn = measureCueEnergy([&]() { mixer.playButton(); });
    long long eTap = measureCueEnergy([&]() { mixer.playAxolotlTap(); });
    long long eBloop = measureCueEnergy([&]() { mixer.playEatBloop(8, 8); });  // tests max pitch shift
    long long eSplash = measureCueEnergy([&]() { mixer.playCue(SoundCue::HOLE_DIVE_SPLASH, 0, 1); });
    long long eWin = measureCueEnergy([&]() { mixer.playVictory(); });
    long long eLose = measureCueEnergy([&]() { mixer.playLose(); });

    assert(eBtn > 10000);
    assert(eTap > 10000);
    assert(eBloop > 10000);
    assert(eSplash > 10000);
    assert(eWin > 10000);
    assert(eLose > 10000);

    PcmAudioMixer pitchMixer;
    pitchMixer.init(bridge);
    pitchMixer.playEatBloop(1, 8);
    std::vector<int16_t> pitchProbe(512 * 2, 0);
    pitchMixer.renderStereoFrames(pitchProbe.data(), 512);
    int positiveZeroCrossings = 0;
    for (int frame = 1; frame < 512; ++frame) {
        if (pitchProbe[static_cast<size_t>((frame - 1) * 2)] <= 0 &&
            pitchProbe[static_cast<size_t>(frame * 2)] > 0) {
            ++positiveZeroCrossings;
        }
    }
    assert(positiveZeroCrossings >= 4 && positiveZeroCrossings <= 8);

    std::cout << "[PASS] testPcmAudioMixer (btn=" << eBtn
              << ", tap=" << eTap
              << ", bloop=" << eBloop
              << ", splash=" << eSplash
              << ", win=" << eWin
              << ", lose=" << eLose << ")\n";
}

void testStageScoringAndStars() {
    // 1x for 25s vs 2x for 12.5s -> identical counted time (25s) and identical score
    StageScoreBreakdown s1x = GameSimulation::computeStageScore(100, 20, 20, 25.0f * 1.0f, 0, false);
    StageScoreBreakdown s2x = GameSimulation::computeStageScore(100, 20, 20, 12.5f * 2.0f, 0, false);
    assert(s1x.totalScore == s2x.totalScore);
    assert(s1x.timeBonus == s2x.timeBonus);
    assert(s1x.earnedStars == 3);
    assert(s1x.firstTryBonus > 0);
    assert(s1x.noBoosterBonus > 0);

    // Using power-ups and retrying reduces score and stars appropriately
    StageScoreBreakdown mid = GameSimulation::computeStageScore(100, 20, 20, 48.0f, 1, false);
    StageScoreBreakdown slow = GameSimulation::computeStageScore(100, 20, 20, 90.0f, 3, true);
    assert(mid.totalScore > slow.totalScore);
    assert(slow.timeBonus == 0);
    assert(slow.noBoosterBonus == 0);
    assert(slow.firstTryBonus == 0);
    assert(slow.earnedStars == 1);
    assert(mid.earnedStars >= 2);

    // Voxel-scaled thresholds keep large 40x55 stages balanced with 20x20 stages
    StageScoreBreakdown bigClean = GameSimulation::computeStageScore(800, 40, 55, 120.0f, 0, false);
    StageScoreBreakdown bigSlow = GameSimulation::computeStageScore(800, 40, 55, 500.0f, 3, true);
    assert(bigClean.baseScore > s1x.baseScore);
    assert(bigClean.earnedStars == 3);
    assert(bigSlow.earnedStars == 1);

    std::cout << "[PASS] testStageScoringAndStars (100-vox 3* score=" << s1x.totalScore
              << ", 800-vox 3* score=" << bigClean.totalScore << ")\n";
}

void testSaveBackupRoundTripAndValidation() {
    SaveBackupData src;
    src.schemaVersion = 1;
    src.highestUnlockedLevel = 42;
    src.currentStageId = 17;
    src.completedLevels.insert(1);
    src.completedLevels.insert(16);
    src.completedLevels.insert(41);
    src.stageRecords[1] = StageRecord{4200, 3};
    src.stageRecords[16] = StageRecord{3100, 2};
    src.stageRecords[41] = StageRecord{1950, 1};
    src.boosters.addTray = 3;
    src.boosters.hand = 1;
    src.boosters.shuffle = 0;
    src.boosters.superShooter = 2;
    src.soundEnabled = false;
    src.colorblindMode = true;
    src.fastSpeed = true;
    src.showFps = true;

    std::string json = LevelLoader::serializeSaveBackupJson(src);
    assert(!json.empty());

    SaveBackupData dst;
    assert(LevelLoader::parseSaveBackupJson(json, 944, dst));
    assert(dst.highestUnlockedLevel == 42);
    assert(dst.currentStageId == 17);
    assert(dst.completedLevels.size() == 3);
    assert(dst.completedLevels.count(16) == 1);
    assert(dst.stageRecords.at(1).bestScore == 4200);
    assert(dst.stageRecords.at(1).bestStars == 3);
    assert(dst.stageRecords.at(41).bestStars == 1);
    assert(dst.boosters.addTray == 3);
    assert(dst.boosters.hand == 1);
    assert(dst.boosters.shuffle == 0);
    assert(dst.boosters.superShooter == 2);
    assert(dst.soundEnabled == false);
    assert(dst.colorblindMode == true);
    assert(dst.fastSpeed == true);
    assert(dst.showFps == true);

    SaveBackupData bad;
    assert(!LevelLoader::parseSaveBackupJson("", 944, bad));
    assert(!LevelLoader::parseSaveBackupJson("{\"game\":\"other\",\"schemaVersion\":1,\"progression\":{}}", 944, bad));
    assert(!LevelLoader::parseSaveBackupJson("{\"game\":\"axolotl-flow\",\"schemaVersion\":99,\"progression\":{}}", 944, bad));
    assert(!LevelLoader::parseSaveBackupJson("{not valid json", 944, bad));

    std::cout << "[PASS] testSaveBackupRoundTripAndValidation\n";
}

void testLandscapeQueueLayoutAndStepAnim() {
    LevelDef def = makeSimpleLevel();
    def.queues[0].push_back(PodDef{1, 1, false, 0, 0});
    def.queues[0].push_back(PodDef{2, 1, false, 0, 0});
    def.queues[0].push_back(PodDef{1, 1, false, 0, 0});

    GameSimulation sim;
    assert(sim.loadLevel(def));

    float portStartX = 0.0f, portFrontZ = 0.0f, portSpacingX = 0.0f, portStepZ = 0.0f;
    sim.getQueueLayout(portStartX, portFrontZ, portSpacingX, portStepZ);
    assert(portFrontZ > static_cast<float>(sim.boardDepth()) * 0.5f + 2.0f);

    sim.setLandscapeLayout(true);
    assert(sim.isLandscapeLayout());
    float landStartX = 0.0f, landFrontZ = 0.0f, landSpacingX = 0.0f, landStepZ = 0.0f;
    sim.getQueueLayout(landStartX, landFrontZ, landSpacingX, landStepZ);
    float rightColX = landStartX + static_cast<float>(sim.colCount() - 1) * landSpacingX;
    assert(rightColX < -(static_cast<float>(sim.boardWidth()) * 0.5f + 2.0f));
    assert(sim.queuePodWorldPos(0, 0).x < -(static_cast<float>(sim.boardWidth()) * 0.5f + 2.0f));

    assert(sim.tapQueueColumn(0));
    assert(sim.queueStepTimers()[0] > 0.0f);
    assert(sim.queueStepStartRows()[0] == 0);

    for (int i = 0; i < 600 && !sim.isLevelWon(); ++i) {
        sim.step(1.0f / 60.0f);
    }
    assert(sim.isLevelWon());
    assert(sim.queueStepTimers()[0] == 0.0f);
    std::cout << "[PASS] testLandscapeQueueLayoutAndStepAnim\n";
}

}  // namespace

int main() {
    testLevelLoaderOnPack0();
    testSimpleClearAndHoleDive();
    testFreezeAndChainLock();
    testKeyUnlocksWallAndWakesDocked();
    testPowerUpBoosters();
    testPngAtlasesAndMeshes();
    testPcmAudioMixer();
    testStageScoringAndStars();
    testSaveBackupRoundTripAndValidation();
    testLandscapeQueueLayoutAndStepAnim();
    std::cout << "All C++14 engine, PNG, mesh, and PCM audio tests passed.\n";
    return 0;
}
