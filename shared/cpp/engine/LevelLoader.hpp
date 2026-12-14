#pragma once

#include "GameTypes.hpp"
#include <array>
#include <map>
#include <string>
#include <vector>

namespace axolotl {

class LevelLoader {
public:
    static bool parseManifestFromJson(const std::string& jsonText, std::vector<ManifestEntry>& outEntries);
    static bool parseLevelFromJson(const std::string& jsonText, LevelDef& outLevel);
    static bool parseLevelFromPackJson(const std::string& packJsonText, int targetLevelId, LevelDef& outLevel);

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
