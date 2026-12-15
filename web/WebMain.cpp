#include "app/AxolotlApp.hpp"
#include "app/PlatformBridge.hpp"

#include <emscripten.h>
#include <emscripten/html5.h>
#include <zlib.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::unordered_map<std::string, std::vector<uint8_t>> gAssets;
EMSCRIPTEN_WEBGL_CONTEXT_HANDLE gGlCtx = 0;

EM_JS(void, jsGetPrefString, (const char* keyPtr, const char* defPtr, char* outBuf, int outCap), {
    var key = 'axolotl_flow_pref:' + UTF8ToString(keyPtr);
    var val = null;
    try {
        if (window.localStorage) {
            val = window.localStorage.getItem(key);
        }
    } catch (e) {}
    if (val === null || val === undefined) {
        if (window.__axolotlMemPrefs && Object.prototype.hasOwnProperty.call(window.__axolotlMemPrefs, key)) {
            val = window.__axolotlMemPrefs[key];
        } else {
            val = UTF8ToString(defPtr);
        }
    }
    stringToUTF8(String(val), outBuf, outCap);
});

EM_JS(void, jsSetPrefString, (const char* keyPtr, const char* valPtr), {
    var key = 'axolotl_flow_pref:' + UTF8ToString(keyPtr);
    var val = UTF8ToString(valPtr);
    if (!window.__axolotlMemPrefs) window.__axolotlMemPrefs = {};
    window.__axolotlMemPrefs[key] = val;
    try {
        if (window.localStorage) {
            window.localStorage.setItem(key, val);
        }
    } catch (e) {}
});

EM_JS(int, jsGetPrefStringLength, (const char* keyPtr, const char* defPtr), {
    var key = 'axolotl_flow_pref:' + UTF8ToString(keyPtr);
    var val = null;
    try {
        if (window.localStorage) {
            val = window.localStorage.getItem(key);
        }
    } catch (e) {}
    if (val === null || val === undefined) {
        if (window.__axolotlMemPrefs && Object.prototype.hasOwnProperty.call(window.__axolotlMemPrefs, key)) {
            val = window.__axolotlMemPrefs[key];
        } else {
            val = UTF8ToString(defPtr);
        }
    }
    return lengthBytesUTF8(String(val)) + 1;
});

EM_JS(int, jsRequestSaveExport, (const char* filenamePtr, const char* jsonPtr), {
    var filename = UTF8ToString(filenamePtr);
    var payload = UTF8ToString(jsonPtr);
    if (typeof window.__axolotlSaveExport === 'function') {
        return window.__axolotlSaveExport(filename, payload) ? 1 : 0;
    }
    try {
        var blob = new Blob([payload], { type: 'application/json' });
        var url = URL.createObjectURL(blob);
        var a = document.createElement('a');
        a.href = url;
        a.download = filename;
        document.body.appendChild(a);
        a.click();
        document.body.removeChild(a);
        setTimeout(function() { URL.revokeObjectURL(url); }, 1000);
        return 1;
    } catch (e) {
        return 0;
    }
});

EM_JS(int, jsRequestSaveImport, (), {
    if (typeof window.__axolotlSaveImport === 'function') {
        return window.__axolotlSaveImport() ? 1 : 0;
    }
    return 0;
});

EM_JS(float, jsGetRefreshHz, (), {
    return (window.__axolotlRefreshHz && window.__axolotlRefreshHz > 30) ? window.__axolotlRefreshHz : 60.0;
});

EM_JS(void, jsLogInfo, (const char* msgPtr), {
    if (typeof console !== 'undefined' && console.info) {
        console.info('[AxolotlFlow]', UTF8ToString(msgPtr));
    }
});

class WebPlatformBridge : public axolotl::PlatformBridge {
public:
    bool readAsset(const std::string& relativePath, std::vector<uint8_t>& outBytes) override {
        auto it = gAssets.find(relativePath);
        if (it == gAssets.end()) {
            outBytes.clear();
            return false;
        }
        outBytes = it->second;
        return true;
    }

    std::string getPrefString(const std::string& key, const std::string& defVal) override {
        int needed = jsGetPrefStringLength(key.c_str(), defVal.c_str());
        if (needed <= 1) return "";
        std::vector<char> buf(static_cast<size_t>(needed), '\0');
        jsGetPrefString(key.c_str(), defVal.c_str(), buf.data(), needed);
        return std::string(buf.data());
    }

    void setPrefString(const std::string& key, const std::string& val) override {
        jsSetPrefString(key.c_str(), val.c_str());
    }

    int getPrefInt(const std::string& key, int defVal) override {
        std::string raw = getPrefString(key, "");
        if (raw.empty()) return defVal;
        char* endPtr = nullptr;
        long parsed = std::strtol(raw.c_str(), &endPtr, 10);
        if (endPtr == raw.c_str() || *endPtr != '\0') return defVal;
        return static_cast<int>(parsed);
    }

    void setPrefInt(const std::string& key, int val) override {
        setPrefString(key, std::to_string(val));
    }

    bool getPrefBool(const std::string& key, bool defVal) override {
        std::string raw = getPrefString(key, "");
        if (raw == "1" || raw == "true") return true;
        if (raw == "0" || raw == "false") return false;
        return defVal;
    }

    void setPrefBool(const std::string& key, bool val) override {
        setPrefString(key, val ? "true" : "false");
    }

    void triggerHapticTick() override {}

    float getDisplayRefreshHz() override {
        return jsGetRefreshHz();
    }

    void logInfo(const std::string& msg) override {
        jsLogInfo(msg.c_str());
    }

    bool requestSaveExport(const std::string& suggestedFilename, const std::string& jsonPayload) override {
        bool launched = jsRequestSaveExport(suggestedFilename.c_str(), jsonPayload.c_str()) != 0;
        if (launched) {
            EM_ASM({
                setTimeout(function() {
                    if (typeof _axolotl_on_save_export_done === 'function') {
                        _axolotl_on_save_export_done(1);
                    } else if (typeof Module !== 'undefined' && Module._axolotl_on_save_export_done) {
                        Module._axolotl_on_save_export_done(1);
                    }
                }, 0);
            });
        }
        return launched;
    }

    bool requestSaveImport() override {
        return jsRequestSaveImport() != 0;
    }
};

std::unique_ptr<WebPlatformBridge> gBridge;
std::unique_ptr<axolotl::AxolotlApp> gApp;
std::string gExportScratch;
std::string gSummaryScratch;

uint32_t readU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE
int axolotl_load_asset_pack(const uint8_t* compressedData, int compressedLen, int uncompressedLen) {
    if (!compressedData || compressedLen <= 0 || uncompressedLen <= 0) return 0;

    std::vector<uint8_t> raw(static_cast<size_t>(uncompressedLen));
    uLongf dstLen = static_cast<uLongf>(uncompressedLen);
    int zRes = uncompress(raw.data(), &dstLen, compressedData, static_cast<uLong>(compressedLen));
    if (zRes != Z_OK || dstLen < 4u) return 0;

    raw.resize(static_cast<size_t>(dstLen));
    size_t pos = 0;
    uint32_t fileCount = readU32LE(raw.data() + pos);
    pos += 4;

    gAssets.clear();
    for (uint32_t i = 0; i < fileCount; ++i) {
        if (pos + 4 > raw.size()) return 0;
        uint32_t pathLen = readU32LE(raw.data() + pos);
        pos += 4;
        if (pos + pathLen + 4 > raw.size()) return 0;
        std::string path(reinterpret_cast<const char*>(raw.data() + pos), pathLen);
        pos += pathLen;

        uint32_t dataLen = readU32LE(raw.data() + pos);
        pos += 4;
        if (pos + dataLen > raw.size()) return 0;
        std::vector<uint8_t> bytes(raw.begin() + static_cast<std::ptrdiff_t>(pos),
                                   raw.begin() + static_cast<std::ptrdiff_t>(pos + dataLen));
        pos += dataLen;
        gAssets[std::move(path)] = std::move(bytes);
    }
    return 1;
}

EMSCRIPTEN_KEEPALIVE
int axolotl_init(const char* canvasSelector, int width, int height) {
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.alpha = EM_FALSE;
    attrs.depth = EM_TRUE;
    attrs.stencil = EM_FALSE;
    attrs.antialias = EM_TRUE;
    attrs.premultipliedAlpha = EM_FALSE;
    attrs.preserveDrawingBuffer = EM_FALSE;
    attrs.majorVersion = 1;
    attrs.minorVersion = 0;
    attrs.enableExtensionsByDefault = EM_TRUE;

    const char* sel = (canvasSelector && canvasSelector[0]) ? canvasSelector : "#axolotl-canvas";
    if (gGlCtx) {
        emscripten_webgl_destroy_context(gGlCtx);
        gGlCtx = 0;
    }
    gGlCtx = emscripten_webgl_create_context(sel, &attrs);
    if (gGlCtx <= 0) {
        return 0;
    }
    emscripten_webgl_make_context_current(gGlCtx);

    gApp.reset();
    gBridge.reset(new WebPlatformBridge());
    gApp.reset(new axolotl::AxolotlApp(*gBridge));
    if (!gApp->init(std::max(1, width), std::max(1, height))) {
        gApp.reset();
        return 0;
    }
    return 1;
}

EMSCRIPTEN_KEEPALIVE
void axolotl_resize(int width, int height) {
    if (gGlCtx) emscripten_webgl_make_context_current(gGlCtx);
    if (gApp) gApp->resize(std::max(1, width), std::max(1, height));
}

EMSCRIPTEN_KEEPALIVE
void axolotl_render_frame(float dt) {
    if (gGlCtx) emscripten_webgl_make_context_current(gGlCtx);
    if (gApp) gApp->renderFrame(dt);
}

EMSCRIPTEN_KEEPALIVE
void axolotl_touch_down(float x, float y) {
    if (gApp) gApp->onTouchDown(x, y);
}

EMSCRIPTEN_KEEPALIVE
void axolotl_touch_dragged(float x, float y) {
    if (gApp) gApp->onTouchDragged(x, y);
}

EMSCRIPTEN_KEEPALIVE
void axolotl_touch_up(float x, float y) {
    if (gApp) gApp->onTouchUp(x, y);
}

EMSCRIPTEN_KEEPALIVE
void axolotl_scroll(float deltaY) {
    if (gApp) gApp->onScroll(deltaY);
}

EMSCRIPTEN_KEEPALIVE
void axolotl_render_audio(int16_t* outStereoInterleaved, int frameCount) {
    if (gApp && outStereoInterleaved && frameCount > 0) {
        gApp->renderAudioFrames(outStereoInterleaved, frameCount);
    } else if (outStereoInterleaved && frameCount > 0) {
        std::memset(outStereoInterleaved, 0, static_cast<size_t>(frameCount) * 2u * sizeof(int16_t));
    }
}

EMSCRIPTEN_KEEPALIVE
const char* axolotl_export_save_json() {
    if (!gApp) return "";
    gExportScratch = gApp->exportSaveBackupJson();
    return gExportScratch.c_str();
}

EMSCRIPTEN_KEEPALIVE
int axolotl_import_save_json(const char* jsonText) {
    if (!gApp || !jsonText) return 0;
    return gApp->importSaveBackupJson(std::string(jsonText)) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void axolotl_on_save_export_done(int success) {
    if (gApp) gApp->onSaveExportCompleted(success != 0);
}

EMSCRIPTEN_KEEPALIVE
int axolotl_on_save_import_done(int success, const char* jsonText) {
    if (!gApp) return 0;
    std::string payload = jsonText ? std::string(jsonText) : std::string();
    return gApp->onSaveImportCompleted(success != 0, payload) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE
void axolotl_open_save_modal() {
    if (gApp) gApp->openSaveModal();
}

EMSCRIPTEN_KEEPALIVE
const char* axolotl_get_progress_summary() {
    if (!gApp) return "";
    gSummaryScratch = gApp->getProgressSummaryText();
    return gSummaryScratch.c_str();
}

EMSCRIPTEN_KEEPALIVE
void axolotl_pause() {
    if (gApp) gApp->onPause();
}

EMSCRIPTEN_KEEPALIVE
void axolotl_resume() {
    if (gApp) gApp->onResume();
}

}  // extern "C"
