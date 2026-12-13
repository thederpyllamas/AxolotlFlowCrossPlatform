#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace axolotl {

class PlatformBridge {
public:
    virtual ~PlatformBridge() = default;

    // Reads a bundled asset relative to the root assets directory (e.g., "levels/manifest.json", "ui/ui_atlas.png")
    virtual bool readAsset(const std::string& relativePath, std::vector<uint8_t>& outBytes) = 0;

    // Persistent preferences (backed by SharedPreferences on Android, NSUserDefaults on iOS)
    virtual std::string getPrefString(const std::string& key, const std::string& defVal) = 0;
    virtual void setPrefString(const std::string& key, const std::string& val) = 0;
    virtual int getPrefInt(const std::string& key, int defVal) = 0;
    virtual void setPrefInt(const std::string& key, int val) = 0;
    virtual bool getPrefBool(const std::string& key, bool defVal) = 0;
    virtual void setPrefBool(const std::string& key, bool val) = 0;

    virtual void triggerHapticTick() = 0;
    virtual float getDisplayRefreshHz() = 0;
    virtual int getDeviceTierHint() = 0;  // Android API level (e.g. 19..35) or iOS major version (e.g. 8..18)
    virtual void logInfo(const std::string& msg) = 0;
};

}  // namespace axolotl
