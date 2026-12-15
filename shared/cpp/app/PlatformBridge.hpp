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
    virtual float getDisplayDensity() { return 1.0f; }
    virtual void logInfo(const std::string& msg) = 0;

    // Cross-platform save backup export/import hooks (implemented per platform).
    // Export/import complete asynchronously via AxolotlApp::onSaveExportCompleted / onSaveImportCompleted.
    virtual bool requestSaveExport(const std::string& suggestedFilename, const std::string& jsonPayload) {
        (void)suggestedFilename;
        (void)jsonPayload;
        return false;
    }
    virtual bool requestSaveImport() {
        return false;
    }
};

}  // namespace axolotl
