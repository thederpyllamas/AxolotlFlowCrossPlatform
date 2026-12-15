package com.axolotlflow.game

import android.content.Context
import android.content.res.AssetManager

class NativeApp(
    context: Context,
    private val onHapticTick: () -> Unit,
    private val onRequestSaveExport: (String, String) -> Boolean,
    private val onRequestSaveImport: () -> Boolean
) {
    companion object {
        init {
            System.loadLibrary("axolotl_core")
        }
    }

    private val prefs = context.getSharedPreferences("axolotl_flow_prefs", Context.MODE_PRIVATE)
    private val displayDensity = context.resources.displayMetrics.density

    external fun nativeCreate(
        assetManager: AssetManager,
        width: Int,
        height: Int,
        refreshHz: Float,
        apiLevel: Int
    ): Boolean

    external fun nativeVulkanSurfaceReady(
        assetManager: AssetManager,
        surface: android.view.Surface,
        width: Int,
        height: Int,
        refreshHz: Float,
        apiLevel: Int
    ): Boolean

    external fun nativeVulkanSurfaceDestroyed()

    external fun nativeResize(width: Int, height: Int, refreshHz: Float)
    external fun nativeRender(dt: Float)
    external fun nativeTouchDown(x: Float, y: Float)
    external fun nativeTouchDragged(x: Float, y: Float)
    external fun nativeTouchUp(x: Float, y: Float)
    external fun nativeFillAudio(pcmOut: ShortArray, frameCount: Int)
    external fun nativePause()
    external fun nativeResume()
    external fun nativeDestroy()
    external fun nativeSaveExportResult(success: Boolean)
    external fun nativeSaveImportResult(success: Boolean, jsonText: String)

    @Suppress("unused")
    fun getPrefString(key: String, defVal: String): String {
        return prefs.getString(key, defVal) ?: defVal
    }

    @Suppress("unused")
    fun setPrefString(key: String, value: String) {
        prefs.edit().putString(key, value).apply()
    }

    @Suppress("unused")
    fun getPrefInt(key: String, defVal: Int): Int {
        return prefs.getInt(key, defVal)
    }

    @Suppress("unused")
    fun setPrefInt(key: String, value: Int) {
        prefs.edit().putInt(key, value).apply()
    }

    @Suppress("unused")
    fun getPrefBool(key: String, defVal: Boolean): Boolean {
        return prefs.getBoolean(key, defVal)
    }

    @Suppress("unused")
    fun setPrefBool(key: String, value: Boolean) {
        prefs.edit().putBoolean(key, value).apply()
    }

    @Suppress("unused")
    fun triggerHapticTick() {
        onHapticTick()
    }

    @Suppress("unused")
    fun getDisplayDensity(): Float {
        return displayDensity
    }

    @Suppress("unused")
    fun requestSaveExport(filename: String, jsonPayload: String): Boolean {
        return onRequestSaveExport(filename, jsonPayload)
    }

    @Suppress("unused")
    fun requestSaveImport(): Boolean {
        return onRequestSaveImport()
    }
}
