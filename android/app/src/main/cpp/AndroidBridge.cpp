#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <jni.h>

#if defined(AXOLOTL_GFX_VULKAN)
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include "gfx/VulkanContext.hpp"
#endif

#include "app/AxolotlApp.hpp"
#include "app/PlatformBridge.hpp"

#include <algorithm>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#define LOG_TAG "AxolotlFlow"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

namespace {

JavaVM* gJvm = nullptr;
jobject gHostObj = nullptr;
jobject gAssetMgrObj = nullptr;
AAssetManager* gAssetMgr = nullptr;

jmethodID gMidGetPrefStr = nullptr;
jmethodID gMidSetPrefStr = nullptr;
jmethodID gMidGetPrefInt = nullptr;
jmethodID gMidSetPrefInt = nullptr;
jmethodID gMidGetPrefBool = nullptr;
jmethodID gMidSetPrefBool = nullptr;
jmethodID gMidGetDisplayDensity = nullptr;
jmethodID gMidHaptic = nullptr;
jmethodID gMidReqSaveExport = nullptr;
jmethodID gMidReqSaveImport = nullptr;

float gRefreshHz = 60.0f;

std::mutex gAudioMutex;
std::unique_ptr<axolotl::AxolotlApp> gApp;
#if defined(AXOLOTL_GFX_VULKAN)
ANativeWindow* gVulkanWindow = nullptr;
#endif

JNIEnv* acquireJniEnv(bool& didAttach) {
    didAttach = false;
    if (!gJvm) return nullptr;
    JNIEnv* env = nullptr;
    jint res = gJvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (res == JNI_EDETACHED) {
        if (gJvm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            didAttach = true;
            return env;
        }
        return nullptr;
    }
    return (res == JNI_OK) ? env : nullptr;
}

class AndroidPlatformBridge : public axolotl::PlatformBridge {
public:
    bool readAsset(const std::string& relativePath, std::vector<uint8_t>& outBytes) override {
        outBytes.clear();
        if (!gAssetMgr) return false;
        AAsset* asset = AAssetManager_open(gAssetMgr, relativePath.c_str(), AASSET_MODE_BUFFER);
        if (!asset) return false;
        off_t len = AAsset_getLength(asset);
        if (len > 0) {
            outBytes.resize(static_cast<size_t>(len));
            int readBytes = AAsset_read(asset, outBytes.data(), static_cast<size_t>(len));
            if (readBytes < 0) {
                outBytes.clear();
                AAsset_close(asset);
                return false;
            }
            outBytes.resize(static_cast<size_t>(readBytes));
        }
        AAsset_close(asset);
        return true;
    }

    std::string getPrefString(const std::string& key, const std::string& defVal) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidGetPrefStr) return defVal;
        jstring jKey = env->NewStringUTF(key.c_str());
        jstring jDef = env->NewStringUTF(defVal.c_str());
        jstring jRes = static_cast<jstring>(env->CallObjectMethod(gHostObj, gMidGetPrefStr, jKey, jDef));
        std::string result = defVal;
        if (jRes) {
            const char* chars = env->GetStringUTFChars(jRes, nullptr);
            if (chars) {
                result = chars;
                env->ReleaseStringUTFChars(jRes, chars);
            }
            env->DeleteLocalRef(jRes);
        }
        env->DeleteLocalRef(jKey);
        env->DeleteLocalRef(jDef);
        if (didAttach) gJvm->DetachCurrentThread();
        return result;
    }

    void setPrefString(const std::string& key, const std::string& val) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidSetPrefStr) return;
        jstring jKey = env->NewStringUTF(key.c_str());
        jstring jVal = env->NewStringUTF(val.c_str());
        env->CallVoidMethod(gHostObj, gMidSetPrefStr, jKey, jVal);
        env->DeleteLocalRef(jKey);
        env->DeleteLocalRef(jVal);
        if (didAttach) gJvm->DetachCurrentThread();
    }

    int getPrefInt(const std::string& key, int defVal) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidGetPrefInt) return defVal;
        jstring jKey = env->NewStringUTF(key.c_str());
        jint r = env->CallIntMethod(gHostObj, gMidGetPrefInt, jKey, static_cast<jint>(defVal));
        env->DeleteLocalRef(jKey);
        if (didAttach) gJvm->DetachCurrentThread();
        return static_cast<int>(r);
    }

    void setPrefInt(const std::string& key, int val) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidSetPrefInt) return;
        jstring jKey = env->NewStringUTF(key.c_str());
        env->CallVoidMethod(gHostObj, gMidSetPrefInt, jKey, static_cast<jint>(val));
        env->DeleteLocalRef(jKey);
        if (didAttach) gJvm->DetachCurrentThread();
    }

    bool getPrefBool(const std::string& key, bool defVal) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidGetPrefBool) return defVal;
        jstring jKey = env->NewStringUTF(key.c_str());
        jboolean r = env->CallBooleanMethod(gHostObj, gMidGetPrefBool, jKey, defVal ? JNI_TRUE : JNI_FALSE);
        env->DeleteLocalRef(jKey);
        if (didAttach) gJvm->DetachCurrentThread();
        return r == JNI_TRUE;
    }

    void setPrefBool(const std::string& key, bool val) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidSetPrefBool) return;
        jstring jKey = env->NewStringUTF(key.c_str());
        env->CallVoidMethod(gHostObj, gMidSetPrefBool, jKey, val ? JNI_TRUE : JNI_FALSE);
        env->DeleteLocalRef(jKey);
        if (didAttach) gJvm->DetachCurrentThread();
    }

    void triggerHapticTick() override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidHaptic) return;
        env->CallVoidMethod(gHostObj, gMidHaptic);
        if (didAttach) gJvm->DetachCurrentThread();
    }

    float getDisplayRefreshHz() override {
        return gRefreshHz;
    }

    float getDisplayDensity() override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidGetDisplayDensity) return 1.0f;
        jfloat density = env->CallFloatMethod(gHostObj, gMidGetDisplayDensity);
        if (didAttach) gJvm->DetachCurrentThread();
        return density > 0.0f ? static_cast<float>(density) : 1.0f;
    }

    void logInfo(const std::string& msg) override {
        LOGI("%s", msg.c_str());
    }

    bool requestSaveExport(const std::string& suggestedFilename, const std::string& jsonPayload) override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidReqSaveExport) return false;
        jstring jFile = env->NewStringUTF(suggestedFilename.c_str());
        jstring jPayload = env->NewStringUTF(jsonPayload.c_str());
        jboolean res = env->CallBooleanMethod(gHostObj, gMidReqSaveExport, jFile, jPayload);
        env->DeleteLocalRef(jFile);
        env->DeleteLocalRef(jPayload);
        if (didAttach) gJvm->DetachCurrentThread();
        return res == JNI_TRUE;
    }

    bool requestSaveImport() override {
        bool didAttach = false;
        JNIEnv* env = acquireJniEnv(didAttach);
        if (!env || !gHostObj || !gMidReqSaveImport) return false;
        jboolean res = env->CallBooleanMethod(gHostObj, gMidReqSaveImport);
        if (didAttach) gJvm->DetachCurrentThread();
        return res == JNI_TRUE;
    }
};

std::unique_ptr<AndroidPlatformBridge> gBridge;

void bindAndroidHost(JNIEnv* env, jobject thiz, jobject assetManager, jfloat refreshHz) {
    if (gHostObj) {
        env->DeleteGlobalRef(gHostObj);
        gHostObj = nullptr;
    }
    if (gAssetMgrObj) {
        env->DeleteGlobalRef(gAssetMgrObj);
        gAssetMgrObj = nullptr;
    }

    gHostObj = env->NewGlobalRef(thiz);
    gAssetMgrObj = env->NewGlobalRef(assetManager);
    gAssetMgr = AAssetManager_fromJava(env, gAssetMgrObj);
    gRefreshHz = static_cast<float>(refreshHz);

    jclass cls = env->GetObjectClass(thiz);
    gMidGetPrefStr = env->GetMethodID(cls, "getPrefString", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
    gMidSetPrefStr = env->GetMethodID(cls, "setPrefString", "(Ljava/lang/String;Ljava/lang/String;)V");
    gMidGetPrefInt = env->GetMethodID(cls, "getPrefInt", "(Ljava/lang/String;I)I");
    gMidSetPrefInt = env->GetMethodID(cls, "setPrefInt", "(Ljava/lang/String;I)V");
    gMidGetPrefBool = env->GetMethodID(cls, "getPrefBool", "(Ljava/lang/String;Z)Z");
    gMidSetPrefBool = env->GetMethodID(cls, "setPrefBool", "(Ljava/lang/String;Z)V");
    gMidGetDisplayDensity = env->GetMethodID(cls, "getDisplayDensity", "()F");
    gMidHaptic = env->GetMethodID(cls, "triggerHapticTick", "()V");
    gMidReqSaveExport = env->GetMethodID(cls, "requestSaveExport", "(Ljava/lang/String;Ljava/lang/String;)Z");
    gMidReqSaveImport = env->GetMethodID(cls, "requestSaveImport", "()Z");
    env->DeleteLocalRef(cls);
}

}  // namespace

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    gJvm = vm;
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_axolotlflow_game_NativeApp_nativeCreate(
    JNIEnv* env, jobject thiz, jobject assetManager, jint width, jint height, jfloat refreshHz, jint apiLevel) {
    bindAndroidHost(env, thiz, assetManager, refreshHz);
    (void)apiLevel;

    {
        std::unique_ptr<axolotl::AxolotlApp> oldApp;
        {
            std::lock_guard<std::mutex> lock(gAudioMutex);
            oldApp = std::move(gApp);
        }
        if (oldApp) oldApp->shutdown();
    }

    gBridge.reset(new AndroidPlatformBridge());
    std::unique_ptr<axolotl::AxolotlApp> newApp(new axolotl::AxolotlApp(*gBridge));
    if (!newApp->init(static_cast<int>(width), static_cast<int>(height))) {
        return JNI_FALSE;
    }

    {
        std::lock_guard<std::mutex> lock(gAudioMutex);
        gApp = std::move(newApp);
    }
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_axolotlflow_game_NativeApp_nativeVulkanSurfaceReady(
    JNIEnv* env, jobject thiz, jobject assetManager, jobject surface,
    jint width, jint height, jfloat refreshHz, jint apiLevel) {
#if defined(AXOLOTL_GFX_VULKAN)
    (void)apiLevel;
    if (!surface) return JNI_FALSE;
    bindAndroidHost(env, thiz, assetManager, refreshHz);

    axolotl::VulkanContext& vk = axolotl::VulkanContext::shared();
    vk.destroySurface();
    if (gVulkanWindow) {
        ANativeWindow_release(gVulkanWindow);
        gVulkanWindow = nullptr;
    }

    gVulkanWindow = ANativeWindow_fromSurface(env, surface);
    if (!gVulkanWindow) return JNI_FALSE;
    if (!vk.setWindow(gVulkanWindow, static_cast<int>(width), static_cast<int>(height))) {
        return JNI_FALSE;
    }

    if (!gApp) {
        gBridge.reset(new AndroidPlatformBridge());
        std::unique_ptr<axolotl::AxolotlApp> newApp(new axolotl::AxolotlApp(*gBridge));
        if (!newApp->init(static_cast<int>(width), static_cast<int>(height))) {
            return JNI_FALSE;
        }
        {
            std::lock_guard<std::mutex> lock(gAudioMutex);
            gApp = std::move(newApp);
        }
    } else {
        gApp->resize(static_cast<int>(width), static_cast<int>(height));
    }
    return JNI_TRUE;
#else
    (void)env; (void)thiz; (void)assetManager; (void)surface;
    (void)width; (void)height; (void)refreshHz; (void)apiLevel;
    return JNI_FALSE;
#endif
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeVulkanSurfaceDestroyed(JNIEnv*, jobject) {
#if defined(AXOLOTL_GFX_VULKAN)
    axolotl::VulkanContext::shared().destroySurface();
    if (gVulkanWindow) {
        ANativeWindow_release(gVulkanWindow);
        gVulkanWindow = nullptr;
    }
#endif
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeResize(JNIEnv*, jobject, jint width, jint height, jfloat refreshHz) {
    gRefreshHz = static_cast<float>(refreshHz);
#if defined(AXOLOTL_GFX_VULKAN)
    axolotl::VulkanContext::shared().onWindowResized(static_cast<int>(width), static_cast<int>(height));
#endif
    if (gApp) {
        gApp->resize(static_cast<int>(width), static_cast<int>(height));
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeRender(JNIEnv*, jobject, jfloat dt) {
    if (!gApp) return;
#if defined(AXOLOTL_GFX_VULKAN)
    axolotl::VulkanContext& vk = axolotl::VulkanContext::shared();
    if (!vk.hasActiveSwapchain()) return;
    if (!vk.beginFrame()) return;
    gApp->renderFrame(static_cast<float>(dt));
    vk.endFrame();
#else
    gApp->renderFrame(static_cast<float>(dt));
#endif
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeTouchDown(JNIEnv*, jobject, jfloat x, jfloat y) {
    if (gApp) {
        gApp->onTouchDown(static_cast<float>(x), static_cast<float>(y));
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeTouchDragged(JNIEnv*, jobject, jfloat x, jfloat y) {
    if (gApp) {
        gApp->onTouchDragged(static_cast<float>(x), static_cast<float>(y));
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeTouchUp(JNIEnv*, jobject, jfloat x, jfloat y) {
    if (gApp) {
        gApp->onTouchUp(static_cast<float>(x), static_cast<float>(y));
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeFillAudio(JNIEnv* env, jobject, jshortArray pcmOut, jint frameCount) {
    if (!pcmOut || frameCount <= 0) return;
    jshort* ptr = env->GetShortArrayElements(pcmOut, nullptr);
    if (!ptr) return;
    {
        std::lock_guard<std::mutex> lock(gAudioMutex);
        if (gApp) {
            gApp->renderAudioFrames(reinterpret_cast<int16_t*>(ptr), static_cast<int>(frameCount));
        } else {
            std::memset(ptr, 0, static_cast<size_t>(frameCount) * 2u * sizeof(jshort));
        }
    }
    env->ReleaseShortArrayElements(pcmOut, ptr, 0);
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativePause(JNIEnv*, jobject) {
    if (gApp) gApp->onPause();
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeResume(JNIEnv*, jobject) {
    if (gApp) gApp->onResume();
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeSaveExportResult(JNIEnv*, jobject, jboolean success) {
    if (gApp) gApp->onSaveExportCompleted(success == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeSaveImportResult(JNIEnv* env, jobject, jboolean success, jstring jsonText) {
    if (!gApp) return;
    std::string str;
    if (jsonText) {
        const char* chars = env->GetStringUTFChars(jsonText, nullptr);
        if (chars) {
            str = chars;
            env->ReleaseStringUTFChars(jsonText, chars);
        }
    }
    gApp->onSaveImportCompleted(success == JNI_TRUE, str);
}

extern "C" JNIEXPORT void JNICALL
Java_com_axolotlflow_game_NativeApp_nativeDestroy(JNIEnv* env, jobject) {
    std::unique_ptr<axolotl::AxolotlApp> dying;
    {
        std::lock_guard<std::mutex> lock(gAudioMutex);
        dying = std::move(gApp);
    }
    if (dying) dying->shutdown();
#if defined(AXOLOTL_GFX_VULKAN)
    axolotl::VulkanContext::shared().shutdown();
    if (gVulkanWindow) {
        ANativeWindow_release(gVulkanWindow);
        gVulkanWindow = nullptr;
    }
#endif
    gBridge.reset();

    if (gHostObj) {
        env->DeleteGlobalRef(gHostObj);
        gHostObj = nullptr;
    }
    if (gAssetMgrObj) {
        env->DeleteGlobalRef(gAssetMgrObj);
        gAssetMgrObj = nullptr;
    }
    gAssetMgr = nullptr;
}
