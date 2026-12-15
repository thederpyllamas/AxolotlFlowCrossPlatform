#include "LevelLoader.hpp"
#include "../math/Math3D.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <utility>

namespace axolotl {
namespace {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

// Pure C++14 tagged value (no std::variant / std::bad_variant_access for iOS 8+ libc++ compatibility)
struct JsonValue {
    enum Type {
        T_NULL = 0,
        T_BOOL,
        T_NUMBER,
        T_STRING,
        T_ARRAY,
        T_OBJECT
    };

    Type type = T_NULL;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    JsonArray arrVal;
    JsonObject objVal;

    void setNull() {
        type = T_NULL;
        strVal.clear();
        arrVal.clear();
        objVal.clear();
    }
    void setBool(bool b) {
        type = T_BOOL;
        boolVal = b;
    }
    void setNumber(double d) {
        type = T_NUMBER;
        numVal = d;
    }
    void setString(std::string s) {
        type = T_STRING;
        strVal = std::move(s);
    }
    void setArray(JsonArray a) {
        type = T_ARRAY;
        arrVal = std::move(a);
    }
    void setObject(JsonObject o) {
        type = T_OBJECT;
        objVal = std::move(o);
    }

    bool isNull() const { return type == T_NULL; }
    bool isObject() const { return type == T_OBJECT; }
    bool isArray() const { return type == T_ARRAY; }
    bool isString() const { return type == T_STRING; }
    bool isNumber() const { return type == T_NUMBER; }
    bool isBool() const { return type == T_BOOL; }

    const JsonObject& asObject() const { return objVal; }
    const JsonArray& asArray() const { return arrVal; }
    const std::string& asString() const { return strVal; }
    double asDouble() const { return numVal; }
    int asInt() const { return static_cast<int>(numVal); }
    bool asBool() const { return boolVal; }

    const JsonValue* get(const std::string& key) const {
        if (type != T_OBJECT) return nullptr;
        auto it = objVal.find(key);
        return it != objVal.end() ? &it->second : nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : s_(src), pos_(0) {}

    bool parse(JsonValue& out) {
        skipWs();
        return parseValue(out);
    }

private:
    const std::string& s_;
    size_t pos_;

    void skipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    bool consume(char ch) {
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == ch) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool parseValue(JsonValue& out) {
        skipWs();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        if (c == '{') return parseObject(out);
        if (c == '[') return parseArray(out);
        if (c == '"') {
            std::string str;
            if (!parseString(str)) return false;
            out.setString(std::move(str));
            return true;
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.setBool(true);
            return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.setBool(false);
            return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.setNull();
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return parseNumber(out);
        }
        return false;
    }

    bool parseString(std::string& out) {
        if (s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\' && pos_ < s_.size()) {
                char esc = s_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseNumber(JsonValue& out) {
        size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        while (pos_ < s_.size() &&
               (std::isdigit(static_cast<unsigned char>(s_[pos_])) ||
                s_[pos_] == '.' || s_[pos_] == 'e' || s_[pos_] == 'E' ||
                s_[pos_] == '+' || s_[pos_] == '-')) {
            ++pos_;
        }
        char* endPtr = nullptr;
        double val = std::strtod(s_.c_str() + start, &endPtr);
        if (endPtr == s_.c_str() + start) return false;
        out.setNumber(val);
        return true;
    }

    bool parseArray(JsonValue& out) {
        if (!consume('[')) return false;
        JsonArray arr;
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            out.setArray(std::move(arr));
            return true;
        }
        while (pos_ < s_.size()) {
            JsonValue elem;
            if (!parseValue(elem)) return false;
            arr.push_back(std::move(elem));
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                out.setArray(std::move(arr));
                return true;
            }
            return false;
        }
        return false;
    }

    bool parseObject(JsonValue& out) {
        if (!consume('{')) return false;
        JsonObject obj;
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            out.setObject(std::move(obj));
            return true;
        }
        while (pos_ < s_.size()) {
            skipWs();
            std::string key;
            if (!parseString(key)) return false;
            if (!consume(':')) return false;
            JsonValue val;
            if (!parseValue(val)) return false;
            obj.emplace(std::move(key), std::move(val));
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                out.setObject(std::move(obj));
                return true;
            }
            return false;
        }
        return false;
    }
};

}  // namespace

bool LevelLoader::parseManifestFromJson(const std::string& jsonText, std::vector<ManifestEntry>& outEntries) {
    JsonValue root;
    JsonParser parser(jsonText);
    if (!parser.parse(root) || !root.isObject()) return false;

    const JsonValue* arrV = root.get("levels");
    if (!arrV || !arrV->isArray()) return false;

    outEntries.clear();
    outEntries.reserve(arrV->asArray().size());
    for (const auto& item : arrV->asArray()) {
        if (!item.isObject()) continue;
        ManifestEntry e;
        const JsonValue* v = nullptr;
        v = item.get("id"); if (v && v->isNumber()) e.id = v->asInt();
        v = item.get("sourceId"); if (v && v->isNumber()) e.sourceId = v->asInt();
        v = item.get("w"); if (v && v->isNumber()) e.width = v->asInt();
        v = item.get("h"); if (v && v->isNumber()) e.depth = v->asInt();
        v = item.get("grade"); if (v && v->isString()) e.grade = v->asString();
        v = item.get("special"); if (v && v->isBool()) e.special = v->asBool();
        outEntries.push_back(std::move(e));
    }
    return !outEntries.empty();
}

static std::array<PaletteColor, kPaletteSize> sGlobalPalette{};
static std::map<int, std::array<PaletteColor, kPaletteSize>> sLevelPalettes{};
static bool sPalettesLoaded = false;

static bool parseLevelObject(const JsonValue& root, LevelDef& outLevel) {
    if (!root.isObject()) return false;

    outLevel = LevelDef{};
    const JsonValue* v = nullptr;
    v = root.get("levelId"); if (v && v->isNumber()) outLevel.id = v->asInt();
    v = root.get("sourceLevelId"); if (v && v->isNumber()) outLevel.sourceId = v->asInt();
    v = root.get("imageWidth"); if (v && v->isNumber()) outLevel.width = v->asInt();
    v = root.get("imageHeight"); if (v && v->isNumber()) outLevel.depth = v->asInt();

    if (outLevel.width < 4 || outLevel.width > kMaxGridW ||
        outLevel.depth < 4 || outLevel.depth > kMaxGridD) {
        return false;
    }

    const JsonValue* frag = root.get("imageFragmentation");
    if (frag && frag->isObject()) {
        const JsonValue* g = frag->get("grade");
        if (g && g->isString()) {
            outLevel.grade = g->asString();
        }
    }
    outLevel.title = "Stage " + std::to_string(outLevel.id);

    const JsonValue* palV = root.get("palette");
    if (!palV) palV = root.get("colorPalette");
    if (palV && palV->isObject()) {
        for (const auto& kv : palV->asObject()) {
            int cid = static_cast<int>(std::strtol(kv.first.c_str(), nullptr, 10));
            if (cid >= 1 && cid < kPaletteSize && kv.second.isString()) {
                outLevel.customPalette[cid] = LevelLoader::parseColorFromHex(
                    static_cast<uint8_t>(cid), kv.second.asString()
                );
                outLevel.hasCustomPalette = true;
            }
        }
    } else if (sPalettesLoaded) {
        auto it = sLevelPalettes.find(outLevel.sourceId);
        if (it != sLevelPalettes.end()) {
            outLevel.customPalette = it->second;
            outLevel.hasCustomPalette = true;
        }
    }

    const JsonValue* holeV = root.get("despawnHole");
    if (holeV && holeV->isObject()) {
        const JsonValue* s = holeV->get("side");
        if (s && s->isNumber()) outLevel.hole.side = s->asInt();
        const JsonValue* t = holeV->get("t");
        if (t && t->isNumber()) outLevel.hole.t = static_cast<float>(t->asDouble());
    } else {
        int side = (outLevel.id - 1) % 4;
        outLevel.hole.side = side;
        outLevel.hole.t = (static_cast<float>(side) + 0.5f) * 0.25f;
    }

    const int cellCount = outLevel.width * outLevel.depth;
    outLevel.picColors.assign(cellCount, -1);
    outLevel.wallMask.assign(cellCount, 0);
    outLevel.keyMask.assign(cellCount, 0);
    outLevel.questionMask.assign(cellCount, 0);

    auto mapColorId = [&](int rawId) -> uint8_t {
        if (rawId >= 1 && rawId < kPaletteSize) {
            return static_cast<uint8_t>(rawId);
        }
        outLevel.usedFallbackColor = true;
        uint32_t h = static_cast<uint32_t>(rawId < 0 ? -rawId : rawId) * 2654435761u;
        return static_cast<uint8_t>(1 + (h % (kPaletteSize - 1)));
    };

    auto recordUniqueColor = [&](uint8_t cid) {
        if (std::find(outLevel.uniqueColorIds.begin(), outLevel.uniqueColorIds.end(), static_cast<int>(cid)) ==
            outLevel.uniqueColorIds.end()) {
            outLevel.uniqueColorIds.push_back(static_cast<int>(cid));
        }
    };

    const JsonValue* rleV = root.get("picRle");
    const JsonValue* picV = root.get("picColorList");
    if (rleV && rleV->isString()) {
        const std::string& rle = rleV->asString();
        int idx = 0;
        size_t pos = 0;
        while (pos < rle.size() && idx < cellCount) {
            size_t comma = rle.find(',', pos);
            if (comma == std::string::npos) comma = rle.size();
            size_t colon = rle.find(':', pos);
            int count = 1;
            int val = -1;
            if (colon != std::string::npos && colon < comma) {
                count = std::max(1, static_cast<int>(std::strtol(rle.c_str() + pos, nullptr, 10)));
                val = static_cast<int>(std::strtol(rle.c_str() + colon + 1, nullptr, 10));
            } else {
                val = static_cast<int>(std::strtol(rle.c_str() + pos, nullptr, 10));
            }
            int8_t mapped = (val == -1) ? -1 : static_cast<int8_t>(mapColorId(val));
            if (mapped > 0) recordUniqueColor(static_cast<uint8_t>(mapped));
            for (int k = 0; k < count && idx < cellCount; ++k) {
                outLevel.picColors[idx++] = mapped;
            }
            pos = comma + 1;
        }
    } else if (picV && picV->isArray()) {
        const auto& arr = picV->asArray();
        int n = std::min(cellCount, static_cast<int>(arr.size()));
        for (int i = 0; i < n; ++i) {
            if (arr[i].isNumber()) {
                int val = arr[i].asInt();
                if (val == -1) {
                    outLevel.picColors[i] = -1;
                } else {
                    uint8_t mapped = mapColorId(val);
                    recordUniqueColor(mapped);
                    outLevel.picColors[i] = static_cast<int8_t>(mapped);
                }
            }
        }
    }

    const JsonValue* wallsV = root.get("wallList");
    if (wallsV && wallsV->isArray()) {
        for (const auto& wObj : wallsV->asArray()) {
            if (!wObj.isObject()) continue;
            const JsonValue* posObj = wObj.get("pos");
            const JsonValue* rV = wObj.get("row");
            if (posObj && posObj->isObject()) {
                int r0 = posObj->get("row") ? posObj->get("row")->asInt() : 0;
                int c0 = posObj->get("col") ? posObj->get("col")->asInt() : 0;
                int rw = wObj.get("width") ? wObj.get("width")->asInt() : 1;
                int rh = wObj.get("height") ? wObj.get("height")->asInt() : 1;
                for (int dr = 0; dr < rh; ++dr) {
                    for (int dc = 0; dc < rw; ++dc) {
                        int rr = r0 + dr;
                        int cc = c0 + dc;
                        if (rr >= 0 && rr < outLevel.depth && cc >= 0 && cc < outLevel.width) {
                            outLevel.wallMask[rr * outLevel.width + cc] = 1;
                        }
                    }
                }
            } else if (rV && wObj.get("col")) {
                int rr = rV->asInt();
                int cc = wObj.get("col")->asInt();
                if (rr >= 0 && rr < outLevel.depth && cc >= 0 && cc < outLevel.width) {
                    outLevel.wallMask[rr * outLevel.width + cc] = 1;
                }
            }
        }
    }

    const JsonValue* keysV = root.get("keysList");
    if (keysV && keysV->isArray()) {
        for (const auto& kObj : keysV->asArray()) {
            if (!kObj.isObject()) continue;
            const JsonValue* rV = kObj.get("row");
            const JsonValue* cV = kObj.get("col");
            if (rV && cV) {
                int rr = rV->asInt();
                int cc = cV->asInt();
                if (rr >= 0 && rr < outLevel.depth && cc >= 0 && cc < outLevel.width) {
                    outLevel.keyMask[rr * outLevel.width + cc] = 1;
                    ++outLevel.totalKeys;
                }
            }
        }
    }

    const JsonValue* qPixV = root.get("questionList");
    if (qPixV && qPixV->isArray()) {
        for (const auto& qObj : qPixV->asArray()) {
            if (!qObj.isObject()) continue;
            const JsonValue* rV = qObj.get("row");
            const JsonValue* cV = qObj.get("col");
            if (rV && cV) {
                int rr = rV->asInt();
                int cc = cV->asInt();
                if (rr >= 0 && rr < outLevel.depth && cc >= 0 && cc < outLevel.width) {
                    outLevel.questionMask[rr * outLevel.width + cc] = 1;
                }
            }
        }
    }

    for (int i = 0; i < cellCount; ++i) {
        if (outLevel.picColors[i] > 0 && outLevel.wallMask[i] == 0) {
            ++outLevel.totalEatableVoxels;
        }
    }

    const JsonValue* matObj = root.get("serpentEggMatrix");
    if (!matObj || !matObj->isObject()) return false;

    outLevel.rowCount = matObj->get("rowCount") ? matObj->get("rowCount")->asInt() : 0;
    outLevel.colCount = matObj->get("colCount") ? matObj->get("colCount")->asInt() : 5;
    outLevel.colCount = clampVal(outLevel.colCount, 1, kMaxQueues);

    const JsonValue* matArrV = matObj->get("matrix");
    if (!matArrV || !matArrV->isArray()) return false;
    const auto& rows = matArrV->asArray();

    int numRows = static_cast<int>(rows.size());
    std::vector<std::vector<PodDef>> gridPods(numRows, std::vector<PodDef>(outLevel.colCount));
    std::vector<std::vector<bool>> validMask(numRows, std::vector<bool>(outLevel.colCount, false));

    for (int r = 0; r < numRows; ++r) {
        if (!rows[r].isArray()) continue;
        const auto& rowArr = rows[r].asArray();
        for (int c = 0; c < outLevel.colCount && c < static_cast<int>(rowArr.size()); ++c) {
            if (rowArr[c].isNull()) continue;
            int colorInt = -1;
            int eatInt = 0;
            if (rowArr[c].isArray() && rowArr[c].asArray().size() >= 2) {
                const auto& pair = rowArr[c].asArray();
                if (pair[0].isNumber() && pair[1].isNumber()) {
                    colorInt = pair[0].asInt();
                    eatInt = pair[1].asInt();
                }
            } else if (rowArr[c].isObject()) {
                const JsonValue* cStr = rowArr[c].get("colorStr");
                const JsonValue* eatV = rowArr[c].get("eatNum");
                if (cStr && eatV) {
                    if (cStr->isNumber()) colorInt = cStr->asInt();
                    else if (cStr->isString()) colorInt = static_cast<int>(std::strtol(cStr->asString().c_str(), nullptr, 10));
                    eatInt = eatV->asInt();
                }
            }
            if (colorInt < 0) continue;
            PodDef p;
            p.colorId = mapColorId(colorInt);
            recordUniqueColor(p.colorId);
            p.bites = std::max(1, eatInt);
            gridPods[r][c] = p;
            validMask[r][c] = true;
        }
    }
    std::sort(outLevel.uniqueColorIds.begin(), outLevel.uniqueColorIds.end());

    const JsonValue* mechList = root.get("mechanismDataList");
    if (mechList && mechList->isArray() && !mechList->asArray().empty()) {
        const auto& mech = mechList->asArray()[0];
        const JsonValue* qData = mech.get("questionEggData");
        if (qData && qData->isObject()) {
            const JsonValue* posList = qData->get("posList");
            if (posList && posList->isArray()) {
                for (const auto& pos : posList->asArray()) {
                    const JsonValue* rV = pos.get("row");
                    const JsonValue* cV = pos.get("col");
                    if (!rV || !cV) continue;
                    int rr = rV->asInt(), cc = cV->asInt();
                    if (rr >= 0 && rr < numRows && cc >= 0 && cc < outLevel.colCount && validMask[rr][cc]) {
                        gridPods[rr][cc].isQuestion = true;
                    }
                }
            }
        }
        const JsonValue* fData = mech.get("freezeEggData");
        if (fData && fData->isObject()) {
            const JsonValue* posList = fData->get("posList");
            const JsonValue* numList = fData->get("numList");
            if (posList && posList->isArray()) {
                const auto& pArr = posList->asArray();
                for (size_t i = 0; i < pArr.size(); ++i) {
                    const JsonValue* rV = pArr[i].get("row");
                    const JsonValue* cV = pArr[i].get("col");
                    if (!rV || !cV) continue;
                    int rr = rV->asInt(), cc = cV->asInt();
                    int fVal = 3;
                    if (numList && numList->isArray() && i < numList->asArray().size()) {
                        fVal = numList->asArray()[i].asInt();
                    }
                    if (rr >= 0 && rr < numRows && cc >= 0 && cc < outLevel.colCount && validMask[rr][cc]) {
                        gridPods[rr][cc].freezeCount = std::max(1, fVal);
                    }
                }
            }
        }
        const JsonValue* chData = mech.get("chainEggData");
        if (chData && chData->isObject()) {
            const JsonValue* posList = chData->get("posList");
            if (posList && posList->isArray()) {
                int nextChainId = 1;
                for (const auto& pairV : posList->asArray()) {
                    if (!pairV.isArray() || pairV.asArray().size() < 2) continue;
                    const auto& a = pairV.asArray()[0];
                    const auto& b = pairV.asArray()[1];
                    if (a.get("row") && a.get("col") && b.get("row") && b.get("col")) {
                        int ra = a.get("row")->asInt(), ca = a.get("col")->asInt();
                        int rb = b.get("row")->asInt(), cb = b.get("col")->asInt();
                        if (ra >= 0 && ra < numRows && ca >= 0 && ca < outLevel.colCount &&
                            rb >= 0 && rb < numRows && cb >= 0 && cb < outLevel.colCount &&
                            validMask[ra][ca] && validMask[rb][cb]) {
                            gridPods[ra][ca].chainId = nextChainId;
                            gridPods[rb][cb].chainId = nextChainId;
                            ++nextChainId;
                        }
                    }
                }
            }
        }
    }

    outLevel.queues.assign(outLevel.colCount, {});
    for (int c = 0; c < outLevel.colCount; ++c) {
        for (int r = 0; r < numRows; ++r) {
            if (validMask[r][c]) {
                outLevel.queues[c].push_back(gridPods[r][c]);
            }
        }
    }

    return true;
}

bool LevelLoader::parseLevelFromJson(const std::string& jsonText, LevelDef& outLevel) {
    JsonValue root;
    JsonParser parser(jsonText);
    if (!parser.parse(root) || !root.isObject()) return false;
    return parseLevelObject(root, outLevel);
}

static bool findLevelSliceInPack(const std::string& src, int targetLevelId, size_t& outStart, size_t& outEnd) {
    const size_t n = src.size();
    size_t pos = 0;

    auto skipWs = [&]() {
        while (pos < n && std::isspace(static_cast<unsigned char>(src[pos]))) ++pos;
    };

    auto readQuotedString = [&](std::string& out) -> bool {
        if (pos >= n || src[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < n) {
            char c = src[pos++];
            if (c == '"') return true;
            if (c == '\\' && pos < n) {
                out.push_back(src[pos++]);
            } else {
                out.push_back(c);
            }
        }
        return false;
    };

    std::string key;
    while (pos < n) {
        if (src[pos] == '"') {
            if (readQuotedString(key) && key == "levels") {
                skipWs();
                if (pos < n && src[pos] == ':') {
                    ++pos;
                    skipWs();
                    if (pos < n && src[pos] == '[') {
                        ++pos;
                        break;
                    }
                }
            }
        } else {
            ++pos;
        }
    }
    if (pos >= n) return false;

    while (pos < n) {
        skipWs();
        if (pos >= n || src[pos] == ']') return false;
        if (src[pos] == ',') {
            ++pos;
            continue;
        }
        if (src[pos] != '{') return false;

        size_t objStart = pos;
        int depth = 0;
        bool inStr = false;
        bool matched = false;
        while (pos < n) {
            char c = src[pos];
            if (inStr) {
                if (c == '\\') {
                    pos += 2;
                    continue;
                }
                if (c == '"') inStr = false;
                ++pos;
                continue;
            }
            if (c == '"') {
                if (depth == 1 && !matched) {
                    if (readQuotedString(key) && key == "levelId") {
                        skipWs();
                        if (pos < n && src[pos] == ':') {
                            ++pos;
                            skipWs();
                            char* endPtr = nullptr;
                            long parsedId = std::strtol(src.c_str() + pos, &endPtr, 10);
                            if (endPtr != src.c_str() + pos && static_cast<int>(parsedId) == targetLevelId) {
                                matched = true;
                            }
                            pos = static_cast<size_t>(endPtr - src.c_str());
                            continue;
                        }
                    }
                    continue;
                }
                inStr = true;
                ++pos;
                continue;
            }
            if (c == '{') {
                ++depth;
            } else if (c == '}') {
                --depth;
                ++pos;
                if (depth == 0) {
                    if (matched) {
                        outStart = objStart;
                        outEnd = pos;
                        return true;
                    }
                    break;
                }
                continue;
            }
            ++pos;
        }
    }
    return false;
}

bool LevelLoader::parseLevelFromPackJson(const std::string& packJsonText, int targetLevelId, LevelDef& outLevel) {
    size_t sliceStart = 0;
    size_t sliceEnd = 0;
    if (findLevelSliceInPack(packJsonText, targetLevelId, sliceStart, sliceEnd)) {
        return parseLevelFromJson(packJsonText.substr(sliceStart, sliceEnd - sliceStart), outLevel);
    }

    JsonValue root;
    JsonParser parser(packJsonText);
    if (!parser.parse(root) || !root.isObject()) return false;
    const JsonValue* arrV = root.get("levels");
    if (!arrV || !arrV->isArray()) return false;
    for (const auto& item : arrV->asArray()) {
        if (!item.isObject()) continue;
        const JsonValue* idV = item.get("levelId");
        if (idV && idV->isNumber() && idV->asInt() == targetLevelId) {
            return parseLevelObject(item, outLevel);
        }
    }
    return false;
}

PaletteColor LevelLoader::parseColorFromHex(uint8_t id, const std::string& hexStr, const std::string& name) {
    size_t start = (hexStr.size() > 0 && hexStr[0] == '#') ? 1 : 0;
    float r = 1.0f, g = 1.0f, b = 1.0f;
    if (hexStr.size() >= start + 6) {
        auto fromHexDigit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return 0;
        };
        int ri = (fromHexDigit(hexStr[start]) << 4) | fromHexDigit(hexStr[start + 1]);
        int gi = (fromHexDigit(hexStr[start + 2]) << 4) | fromHexDigit(hexStr[start + 3]);
        int bi = (fromHexDigit(hexStr[start + 4]) << 4) | fromHexDigit(hexStr[start + 5]);
        r = static_cast<float>(ri) / 255.0f;
        g = static_cast<float>(gi) / 255.0f;
        b = static_cast<float>(bi) / 255.0f;
    }
    float hr = clampf(r * 1.12f + 0.05f, 0.0f, 1.0f);
    float hg = clampf(g * 1.12f + 0.05f, 0.0f, 1.0f);
    float hb = clampf(b * 1.12f + 0.05f, 0.0f, 1.0f);
    float sr = clampf(r * 0.80f, 0.0f, 1.0f);
    float sg = clampf(g * 0.78f, 0.0f, 1.0f);
    float sb = clampf(b * 0.84f, 0.0f, 1.0f);
    float er = r * 0.06f;
    float eg = g * 0.06f;
    float eb = b * 0.06f;
    std::string hexFormatted = (start == 0) ? ("#" + hexStr) : hexStr;
    return PaletteColor{id, r, g, b, hr, hg, hb, sr, sg, sb, er, eg, eb, name.empty() ? hexFormatted : name, hexFormatted};
}

bool LevelLoader::parsePalettesFromJson(
    const std::string& jsonText,
    std::array<PaletteColor, kPaletteSize>& outGlobalPalette,
    std::map<int, std::array<PaletteColor, kPaletteSize>>& outLevelPalettes) {
    JsonValue root;
    JsonParser parser(jsonText);
    if (!parser.parse(root) || !root.isObject()) return false;

    const JsonValue* gObj = root.get("globalPalette");
    if (gObj && gObj->isObject()) {
        for (const auto& kv : gObj->asObject()) {
            int cid = static_cast<int>(std::strtol(kv.first.c_str(), nullptr, 10));
            if (cid >= 1 && cid < kPaletteSize && kv.second.isString()) {
                outGlobalPalette[cid] = parseColorFromHex(static_cast<uint8_t>(cid), kv.second.asString());
            }
        }
    }

    const JsonValue* lObj = root.get("levelPalettes");
    if (lObj && lObj->isObject()) {
        for (const auto& lkv : lObj->asObject()) {
            int sid = static_cast<int>(std::strtol(lkv.first.c_str(), nullptr, 10));
            if (sid <= 0 || !lkv.second.isObject()) continue;
            std::array<PaletteColor, kPaletteSize> levelPal{};
            for (const auto& ckv : lkv.second.asObject()) {
                int cid = static_cast<int>(std::strtol(ckv.first.c_str(), nullptr, 10));
                if (cid >= 1 && cid < kPaletteSize && ckv.second.isString()) {
                    levelPal[cid] = parseColorFromHex(static_cast<uint8_t>(cid), ckv.second.asString());
                }
            }
            outLevelPalettes[sid] = levelPal;
        }
    }
    return true;
}

bool LevelLoader::loadPaletteRegistry(const std::string& jsonText) {
    if (parsePalettesFromJson(jsonText, sGlobalPalette, sLevelPalettes)) {
        sPalettesLoaded = true;
        return true;
    }
    return false;
}

bool LevelLoader::hasLevelPalette(int sourceLevelId) {
    return sLevelPalettes.find(sourceLevelId) != sLevelPalettes.end();
}

bool LevelLoader::getLevelPalette(int sourceLevelId, std::array<PaletteColor, kPaletteSize>& outPalette) {
    auto it = sLevelPalettes.find(sourceLevelId);
    if (it != sLevelPalettes.end()) {
        outPalette = it->second;
        return true;
    }
    return false;
}

void LevelLoader::clearPaletteRegistry() {
    sGlobalPalette.fill(PaletteColor{});
    sLevelPalettes.clear();
    sPalettesLoaded = false;
}

std::string LevelLoader::serializeSaveBackupJson(const SaveBackupData& data) {
    std::string out;
    out.reserve(1024);
    out += "{\n";
    out += "  \"schemaVersion\": 1,\n";
    out += "  \"game\": \"axolotl-flow\",\n";
    out += "  \"progression\": {\n";
    out += "    \"highestUnlockedLevel\": " + std::to_string(std::max(1, data.highestUnlockedLevel)) + ",\n";
    out += "    \"currentStageId\": " + std::to_string(std::max(1, data.currentStageId)) + ",\n";
    out += "    \"completedLevels\": [";
    bool firstComp = true;
    for (int id : data.completedLevels) {
        if (id < 1) continue;
        if (!firstComp) out += ", ";
        out += std::to_string(id);
        firstComp = false;
    }
    out += "],\n";
    out += "    \"stageRecords\": [";
    std::vector<int> recIds;
    recIds.reserve(data.stageRecords.size());
    for (const auto& kv : data.stageRecords) {
        if (kv.first >= 1 && (kv.second.bestScore > 0 || kv.second.bestStars > 0)) {
            recIds.push_back(kv.first);
        }
    }
    std::sort(recIds.begin(), recIds.end());
    for (size_t i = 0; i < recIds.size(); ++i) {
        const StageRecord& r = data.stageRecords.at(recIds[i]);
        if (i > 0) out += ",";
        out += "\n      {\"id\": " + std::to_string(recIds[i]) +
               ", \"bestScore\": " + std::to_string(std::max(0, r.bestScore)) +
               ", \"bestStars\": " + std::to_string(clampVal(r.bestStars, 0, 3)) + "}";
    }
    if (!recIds.empty()) out += "\n    ";
    out += "]\n";
    out += "  },\n";
    out += "  \"boosters\": {\n";
    out += "    \"addTray\": " + std::to_string(clampVal(data.boosters.addTray, 0, 99)) + ",\n";
    out += "    \"hand\": " + std::to_string(clampVal(data.boosters.hand, 0, 99)) + ",\n";
    out += "    \"shuffle\": " + std::to_string(clampVal(data.boosters.shuffle, 0, 99)) + ",\n";
    out += "    \"superShooter\": " + std::to_string(clampVal(data.boosters.superShooter, 0, 99)) + "\n";
    out += "  },\n";
    out += "  \"preferences\": {\n";
    out += std::string("    \"soundEnabled\": ") + (data.soundEnabled ? "true" : "false") + ",\n";
    out += std::string("    \"colorblindMode\": ") + (data.colorblindMode ? "true" : "false") + ",\n";
    out += std::string("    \"fastSpeed\": ") + (data.fastSpeed ? "true" : "false") + ",\n";
    out += std::string("    \"showFps\": ") + (data.showFps ? "true" : "false") + "\n";
    out += "  }\n";
    out += "}\n";
    return out;
}

bool LevelLoader::parseSaveBackupJson(const std::string& jsonText, int totalStages, SaveBackupData& outData) {
    if (jsonText.empty() || jsonText.size() > (2u * 1024u * 1024u)) return false;
    int maxStages = std::max(1, totalStages);

    JsonValue root;
    JsonParser parser(jsonText);
    if (!parser.parse(root) || !root.isObject()) return false;

    const JsonValue* gameV = root.get("game");
    if (!gameV || !gameV->isString() || gameV->asString() != "axolotl-flow") return false;

    const JsonValue* verV = root.get("schemaVersion");
    if (!verV || !verV->isNumber() || verV->asInt() != 1) return false;

    const JsonValue* progV = root.get("progression");
    if (!progV || !progV->isObject()) return false;

    SaveBackupData parsed;
    parsed.schemaVersion = 1;

    const JsonValue* highestV = progV->get("highestUnlockedLevel");
    if (highestV && highestV->isNumber()) {
        parsed.highestUnlockedLevel = clampVal(highestV->asInt(), 1, maxStages);
    }

    const JsonValue* compV = progV->get("completedLevels");
    if (compV) {
        if (!compV->isArray()) return false;
        for (const auto& item : compV->asArray()) {
            if (!item.isNumber()) continue;
            int id = item.asInt();
            if (id >= 1 && id <= maxStages) {
                parsed.completedLevels.insert(id);
                if (id + 1 <= maxStages) {
                    parsed.highestUnlockedLevel = std::max(parsed.highestUnlockedLevel, id + 1);
                }
            }
        }
    }

    const JsonValue* recV = progV->get("stageRecords");
    if (recV) {
        if (!recV->isArray()) return false;
        for (const auto& item : recV->asArray()) {
            if (!item.isObject()) continue;
            const JsonValue* idV = item.get("id");
            if (!idV || !idV->isNumber()) continue;
            int id = idV->asInt();
            if (id < 1 || id > maxStages) continue;
            const JsonValue* scoreV = item.get("bestScore");
            const JsonValue* starsV = item.get("bestStars");
            StageRecord rec;
            rec.bestScore = (scoreV && scoreV->isNumber()) ? std::max(0, scoreV->asInt()) : 0;
            rec.bestStars = (starsV && starsV->isNumber()) ? clampVal(starsV->asInt(), 0, 3) : 0;
            if (rec.bestScore > 0 || rec.bestStars > 0) {
                parsed.stageRecords[id] = rec;
                parsed.completedLevels.insert(id);
                if (id + 1 <= maxStages) {
                    parsed.highestUnlockedLevel = std::max(parsed.highestUnlockedLevel, id + 1);
                }
            }
        }
    }

    const JsonValue* curV = progV->get("currentStageId");
    if (curV && curV->isNumber()) {
        parsed.currentStageId = clampVal(curV->asInt(), 1, parsed.highestUnlockedLevel);
    } else {
        parsed.currentStageId = parsed.highestUnlockedLevel;
    }

    const JsonValue* boostV = root.get("boosters");
    if (boostV) {
        if (!boostV->isObject()) return false;
        const JsonValue* addV = boostV->get("addTray");
        const JsonValue* handV = boostV->get("hand");
        const JsonValue* shufV = boostV->get("shuffle");
        const JsonValue* blastV = boostV->get("superShooter");
        if (addV && addV->isNumber()) parsed.boosters.addTray = clampVal(addV->asInt(), 0, 99);
        if (handV && handV->isNumber()) parsed.boosters.hand = clampVal(handV->asInt(), 0, 99);
        if (shufV && shufV->isNumber()) parsed.boosters.shuffle = clampVal(shufV->asInt(), 0, 99);
        if (blastV && blastV->isNumber()) parsed.boosters.superShooter = clampVal(blastV->asInt(), 0, 99);
    }

    const JsonValue* prefV = root.get("preferences");
    if (prefV) {
        if (!prefV->isObject()) return false;
        const JsonValue* sndV = prefV->get("soundEnabled");
        const JsonValue* cbV = prefV->get("colorblindMode");
        const JsonValue* spdV = prefV->get("fastSpeed");
        const JsonValue* fpsV = prefV->get("showFps");
        if (sndV && sndV->isBool()) parsed.soundEnabled = sndV->asBool();
        if (cbV && cbV->isBool()) parsed.colorblindMode = cbV->asBool();
        if (spdV && spdV->isBool()) parsed.fastSpeed = spdV->asBool();
        if (fpsV && fpsV->isBool()) parsed.showFps = fpsV->asBool();
    }

    outData = std::move(parsed);
    return true;
}

}  // namespace axolotl
