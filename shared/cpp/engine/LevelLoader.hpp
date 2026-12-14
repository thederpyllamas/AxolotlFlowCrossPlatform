#pragma once

#include "GameTypes.hpp"
#include <array>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace axolotl {

struct SaveBackupData {
    int schemaVersion = 1;
    int highestUnlockedLevel = 1;
    int currentStageId = 1;
    std::set<int> completedLevels;
    std::unordered_map<int, StageRecord> stageRecords;
    PowerUpCharges boosters;
    bool soundEnabled = true;
    bool colorblindMode = false;
    bool fastSpeed = false;
    bool showFps = false;
};

class LevelLoader {
public:
    static bool parseManifestFromJson(const std::string& jsonText, std::vector<ManifestEntry>& outEntries);
    static bool parseLevelFromJson(const std::string& jsonText, LevelDef& outLevel);
    static bool parseLevelFromPackJson(const std::string& packJsonText, int targetLevelId, LevelDef& outLevel);

    // Portable cross-platform save backup JSON serialization & validation
    static std::string serializeSaveBackupJson(const SaveBackupData& data);
    static bool parseSaveBackupJson(const std::string& jsonText, int totalStages, SaveBackupData& outData);

    // Color Palette parsing and registry management
    static PaletteColor parseColorFromHex(uint8_t id, const std::string& hexStr, const std::string& name = "");
    static bool parsePalettesFromJson(
        const std::string& jsonText,
        std::array<PaletteColor, kPaletteSize>& outGlobalPalette,
        std::map<int, std::array<PaletteColor, kPaletteSize>>& outLevelPalettes);
    static bool loadPaletteRegistry(const std::string& jsonText);
    static bool hasLevelPalette(int sourceLevelId);
    static bool getLevelPalette(int sourceLevelId, std::array<PaletteColor, kPaletteSize>& outPalette);
    static void clearPaletteRegistry();
};

}  // namespace axolotl
