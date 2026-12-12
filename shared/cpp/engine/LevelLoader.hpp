#pragma once

#include "GameTypes.hpp"
#include <string>
#include <vector>

namespace axolotl {

class LevelLoader {
public:
    static bool parseManifestFromJson(const std::string& jsonText, std::vector<ManifestEntry>& outEntries);
    static bool parseLevelFromJson(const std::string& jsonText, LevelDef& outLevel);
    static bool parseLevelFromPackJson(const std::string& packJsonText, int targetLevelId, LevelDef& outLevel);
};

}  // namespace axolotl
