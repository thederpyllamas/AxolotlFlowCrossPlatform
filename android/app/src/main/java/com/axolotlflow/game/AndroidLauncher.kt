package com.axolotlflow.game

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioManager
import android.media.AudioTrack
import android.opengl.GLSurfaceView
import android.os.Build
import android.os.Bundle
import android.os.VibrationEffect
import android.os.Vibrator
import android.os.VibratorManager
import android.view.MotionEvent
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowManager
import java.nio.charset.StandardCharsets
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class AndroidLauncher : Activity() {
    private var glView: GLSurfaceView? = null
    private var vkView: SurfaceView? = null
    private lateinit var nativeApp: NativeApp

    private var vibrator: Vibrator? = null
    private var peakRefreshHz: Float = 60f
    private var glSurfaceReady = false

    private val vkLock = Object()
    private var vkThread: Thread? = null
    private var vkRunning = false
    private var vkPaused = true
    private var vkSurfaceReady = false
    private var vkSurfaceDirty = false
    private var vkPendingSurface: Surface? = null
    private var vkPendingWidth = 1
    private var vkPendingHeight = 1
    private var vkDestroyingSurface = false
    private var vkPausePending = false
    private var vkResumePending = false

    @Volatile
    private var audioRunning = false
    private var audioThread: Thread? = null

    private val touchLock = Any()
    private val touchCap = 64
    private val touchTypes = IntArray(touchCap)
    private val touchXs = FloatArray(touchCap)
    private val touchYs = FloatArray(touchCap)
    private var touchHead = 0
    private var touchTail = 0
    private var touchCount = 0

    private val drainTypes = IntArray(touchCap)
    private val drainXs = FloatArray(touchCap)
    private val drainYs = FloatArray(touchCap)

    private fun enqueueTouch(type: Int, x: Float, y: Float) {
        synchronized(touchLock) {
            if (touchCount == touchCap) {
                touchHead = (touchHead + 1) % touchCap
                touchCount--
            }
            touchTypes[touchTail] = type
            touchXs[touchTail] = x
            touchYs[touchTail] = y
            touchTail = (touchTail + 1) % touchCap
            touchCount++
        }
    }

    private val saveQueueLock = Any()
    private var pendingExportJson: String? = null
    private var pendingExportResult: Boolean? = null
    private var pendingImportResult: Pair<Boolean, String>? = null

    companion object {
        private const val REQ_EXPORT_SAVE = 9101
        private const val REQ_IMPORT_SAVE = 9102
        private const val MAX_IMPORT_BYTES = 2 * 1024 * 1024
    }

    private fun drainTouchesOnRenderThread() {
        var count: Int
        synchronized(touchLock) {
            count = touchCount
            for (i in 0 until count) {
                val idx = (touchHead + i) % touchCap
                drainTypes[i] = touchTypes[idx]
                drainXs[i] = touchXs[idx]
                drainYs[i] = touchYs[idx]
            }
            touchHead = 0
            touchTail = 0
            touchCount = 0
        }
        for (i in 0 until count) {
            when (drainTypes[i]) {
                0 -> nativeApp.nativeTouchDown(drainXs[i], drainYs[i])
                1 -> nativeApp.nativeTouchDragged(drainXs[i], drainYs[i])
                else -> nativeApp.nativeTouchUp(drainXs[i], drainYs[i])
            }
        }

        var exportRes: Boolean?
        var importRes: Pair<Boolean, String>?
        synchronized(saveQueueLock) {
            exportRes = pendingExportResult
            pendingExportResult = null
            importRes = pendingImportResult
            pendingImportResult = null
        }
        if (exportRes != null) {
            nativeApp.nativeSaveExportResult(exportRes!!)
        }
        if (importRes != null) {
            nativeApp.nativeSaveImportResult(importRes!!.first, importRes!!.second)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        vibrator = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            (getSystemService(Context.VIBRATOR_MANAGER_SERVICE) as? VibratorManager)?.defaultVibrator
        } else {
            @Suppress("DEPRECATION")
            getSystemService(Context.VIBRATOR_SERVICE) as? Vibrator
        }

        requestMaxDisplayMode()
        nativeApp = NativeApp(
            context = this,
            onHapticTick = { triggerHapticTick() },
            onRequestSaveExport = { filename, jsonPayload -> launchSaveExportPicker(filename, jsonPayload) },
            onRequestSaveImport = { launchSaveImportPicker() }
        )

        if (BuildConfig.USE_VULKAN) {
            setupVulkanSurfaceView()
        } else {
            setupLegacyGlesView()
        }

        applyImmersiveUi()
    }

    private fun launchSaveExportPicker(filename: String, jsonPayload: String): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.KITKAT) return false
        synchronized(saveQueueLock) {
            pendingExportJson = jsonPayload
        }
        runOnUiThread {
            try {
                val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "application/json"
                    putExtra(Intent.EXTRA_TITLE, filename)
                }
                @Suppress("DEPRECATION")
                startActivityForResult(intent, REQ_EXPORT_SAVE)
            } catch (_: Throwable) {
                synchronized(saveQueueLock) {
                    pendingExportJson = null
                    pendingExportResult = false
                }
            }
        }
        return true
    }

    private fun launchSaveImportPicker(): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.KITKAT) return false
        runOnUiThread {
            try {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "*/*"
                }
                @Suppress("DEPRECATION")
                startActivityForResult(intent, REQ_IMPORT_SAVE)
            } catch (_: Throwable) {
                synchronized(saveQueueLock) {
                    pendingImportResult = Pair(false, "")
                }
            }
        }
        return true
    }

    @Deprecated("Using Activity.onActivityResult for API 19+ compatibility without AndroidX dependency")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == REQ_EXPORT_SAVE) {
            val payload: String?
            synchronized(saveQueueLock) {
                payload = pendingExportJson
                pendingExportJson = null
            }
            val uri = data?.data
            if (resultCode != RESULT_OK || uri == null || payload == null) {
                synchronized(saveQueueLock) {
                    pendingExportResult = false
                }
                return
            }
            var ok = false
            try {
                contentResolver.openOutputStream(uri)?.use { os ->
                    os.write(payload.toByteArray(StandardCharsets.UTF_8))
                    os.flush()
                    ok = true
                }
            } catch (_: Throwable) {
                ok = false
            }
            synchronized(saveQueueLock) {
                pendingExportResult = ok
            }
        } else if (requestCode == REQ_IMPORT_SAVE) {
            val uri = data?.data
            if (resultCode != RESULT_OK || uri == null) {
                synchronized(saveQueueLock) {
                    pendingImportResult = Pair(false, "")
                }
                return
            }
            var ok = false
            var text = ""
            try {
                contentResolver.openInputStream(uri)?.use { ins ->
                    val buf = ByteArray(4096)
                    val out = java.io.ByteArrayOutputStream()
                    var total = 0
                    while (true) {
                        val n = ins.read(buf)
                        if (n <= 0) break
                        total += n
                        if (total > MAX_IMPORT_BYTES) {
                            throw IllegalStateException("Save file too large")
                        }
                        out.write(buf, 0, n)
                    }
                    text = out.toString("UTF-8")
                    ok = text.isNotEmpty()
                }
            } catch (_: Throwable) {
                ok = false
                text = ""
            }
            synchronized(saveQueueLock) {
                pendingImportResult = Pair(ok, text)
            }
        }
    }

    private fun setupLegacyGlesView() {
        val view = object : GLSurfaceView(this) {
            override fun onTouchEvent(event: MotionEvent): Boolean {
                val x = event.x
                val y = event.y
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN -> enqueueTouch(0, x, y)
                    MotionEvent.ACTION_MOVE -> enqueueTouch(1, x, y)
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> enqueueTouch(2, x, y)
                }
                return true
            }
        }.apply {
            setEGLContextClientVersion(2)
            setEGLConfigChooser(8, 8, 8, 8, 16, 0)
            preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                private var lastNs = System.nanoTime()

                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                    lastNs = System.nanoTime()
                    glSurfaceReady = true
                    nativeApp.nativeCreate(
                        assets,
                        width.coerceAtLeast(1),
                        height.coerceAtLeast(1),
                        peakRefreshHz,
                        Build.VERSION.SDK_INT
                    )
                }

                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                    lastNs = System.nanoTime()
                    nativeApp.nativeResize(width, height, peakRefreshHz)
                }

                override fun onDrawFrame(gl: GL10?) {
                    val now = System.nanoTime()
                    val dt = ((now - lastNs) / 1_000_000_000.0).toFloat()
                    lastNs = now
                    drainTouchesOnRenderThread()
                    nativeApp.nativeRender(dt)
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }

        glView = view
        setContentView(view)
        configureHighRefreshRate(view)
    }

    private fun setupVulkanSurfaceView() {
        startVulkanThread()
        val view = object : SurfaceView(this) {
            override fun onTouchEvent(event: MotionEvent): Boolean {
                val x = event.x
                val y = event.y
                when (event.actionMasked) {
                    MotionEvent.ACTION_DOWN -> enqueueTouch(0, x, y)
                    MotionEvent.ACTION_MOVE -> enqueueTouch(1, x, y)
                    MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> enqueueTouch(2, x, y)
                }
                return true
            }
        }
        view.holder.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(holder: SurfaceHolder) {
                applySurfaceFrameRate(holder.surface)
            }

            override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                applySurfaceFrameRate(holder.surface)
                if (width <= 0 || height <= 0) return
                synchronized(vkLock) {
                    vkPendingSurface = holder.surface
                    vkPendingWidth = width
                    vkPendingHeight = height
                    vkSurfaceDirty = true
                    vkSurfaceReady = true
                    vkLock.notifyAll()
                }
            }

            override fun surfaceDestroyed(holder: SurfaceHolder) {
                synchronized(vkLock) {
                    vkDestroyingSurface = true
                    vkSurfaceReady = false
                    vkLock.notifyAll()
                    var waiting = true
                    while (waiting && vkDestroyingSurface && vkThread?.isAlive == true) {
                        try {
                            vkLock.wait()
                        } catch (_: InterruptedException) {
                            waiting = false
                        }
                    }
                }
            }
        })
        vkView = view
        setContentView(view)
    }

    private fun startVulkanThread() {
        synchronized(vkLock) {
            if (vkRunning) return
            vkRunning = true
        }
        vkThread = Thread {
            var lastNs = System.nanoTime()
            var hasCreated = false
            var loopRunning = true
            while (loopRunning) {
                var surfaceToSetup: Surface? = null
                var setupW = 1
                var setupH = 1
                var doDestroySurface = false
                var doPause = false
                var doResume = false
                var canRender = false

                synchronized(vkLock) {
                    var waitInterrupted = false
                    while (vkRunning && !vkDestroyingSurface && !vkPausePending && !vkResumePending &&
                        !(vkSurfaceReady && !vkPaused && vkPendingSurface != null) && !waitInterrupted
                    ) {
                        try {
                            vkLock.wait()
                        } catch (_: InterruptedException) {
                            if (!vkRunning) {
                                waitInterrupted = true
                            }
                        }
                    }
                    if (!vkRunning && !vkDestroyingSurface) {
                        loopRunning = false
                    } else if (vkDestroyingSurface) {
                        doDestroySurface = true
                    } else {
                        if (vkPausePending) {
                            vkPausePending = false
                            doPause = true
                        }
                        if (vkResumePending) {
                            vkResumePending = false
                            doResume = true
                        }
                        if (vkSurfaceDirty && vkPendingSurface != null) {
                            surfaceToSetup = vkPendingSurface
                            setupW = vkPendingWidth
                            setupH = vkPendingHeight
                            vkSurfaceDirty = false
                        }
                        canRender = vkSurfaceReady && !vkPaused && !vkDestroyingSurface
                    }
                }

                if (!loopRunning) {
                    break
                }

                if (doDestroySurface) {
                    nativeApp.nativeVulkanSurfaceDestroyed()
                    synchronized(vkLock) {
                        vkSurfaceReady = false
                        vkPendingSurface = null
                        vkSurfaceDirty = false
                        vkDestroyingSurface = false
                        vkLock.notifyAll()
                    }
                    continue
                }

                if (doPause && hasCreated) {
                    nativeApp.nativePause()
                }

                if (surfaceToSetup != null) {
                    hasCreated = nativeApp.nativeVulkanSurfaceReady(
                        assets,
                        surfaceToSetup!!,
                        setupW,
                        setupH,
                        peakRefreshHz,
                        Build.VERSION.SDK_INT
                    )
                    lastNs = System.nanoTime()
                }

                if (doResume && hasCreated) {
                    nativeApp.nativeResume()
                    lastNs = System.nanoTime()
                }

                if (canRender && hasCreated) {
                    val now = System.nanoTime()
                    val dt = ((now - lastNs) / 1_000_000_000.0).toFloat()
                    lastNs = now
                    drainTouchesOnRenderThread()
                    nativeApp.nativeRender(dt)
                }
            }
            nativeApp.nativeDestroy()
        }.apply {
            name = "AxolotlVulkanRender"
            start()
        }
    }

    private fun stopVulkanThread() {
        synchronized(vkLock) {
            vkRunning = false
            vkPaused = true
            vkLock.notifyAll()
        }
        try {
            vkThread?.join(1500)
        } catch (_: InterruptedException) {}
        vkThread = null
    }

    override fun onResume() {
        super.onResume()
        requestMaxDisplayMode()
        applyImmersiveUi()
        if (BuildConfig.USE_VULKAN) {
            synchronized(vkLock) {
                vkPaused = false
                vkResumePending = true
                vkLock.notifyAll()
            }
        } else {
            glView?.onResume()
            if (glSurfaceReady) {
                glView?.queueEvent { nativeApp.nativeResume() }
            }
        }
        startAudioThread()
    }

    override fun onPause() {
        stopAudioThread()
        if (BuildConfig.USE_VULKAN) {
            synchronized(vkLock) {
                vkPaused = true
                vkPausePending = true
                vkLock.notifyAll()
            }
        } else {
            if (glSurfaceReady) {
                glView?.queueEvent { nativeApp.nativePause() }
            }
            glView?.onPause()
        }
        super.onPause()
    }

    override fun onDestroy() {
        stopAudioThread()
        if (BuildConfig.USE_VULKAN) {
            stopVulkanThread()
        } else if (glSurfaceReady) {
            glView?.queueEvent { nativeApp.nativeDestroy() }
        }
        super.onDestroy()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) applyImmersiveUi()
    }

    @Suppress("DEPRECATION")
    private fun applyImmersiveUi() {
        window.decorView.systemUiVisibility = (
            View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
                View.SYSTEM_UI_FLAG_FULLSCREEN or
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
            )
    }

    private fun startAudioThread() {
        if (audioRunning) return
        audioRunning = true
        audioThread = Thread {
            val sampleRate = 22050
            val framesPerChunk = 512
            val minBufBytes = AudioTrack.getMinBufferSize(
                sampleRate,
                AudioFormat.CHANNEL_OUT_STEREO,
                AudioFormat.ENCODING_PCM_16BIT
            ).coerceAtLeast(framesPerChunk * 4 * 2)

            val track = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
                AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_GAME)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build()
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setSampleRate(sampleRate)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .build()
                    )
                    .setBufferSizeInBytes(minBufBytes)
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .build()
            } else {
                @Suppress("DEPRECATION")
                AudioTrack(
                    AudioManager.STREAM_MUSIC,
                    sampleRate,
                    AudioFormat.CHANNEL_OUT_STEREO,
                    AudioFormat.ENCODING_PCM_16BIT,
                    minBufBytes,
                    AudioTrack.MODE_STREAM
                )
            }

            val pcm = ShortArray(framesPerChunk * 2)
            try {
                track.play()
                while (audioRunning) {
                    nativeApp.nativeFillAudio(pcm, framesPerChunk)
                    track.write(pcm, 0, pcm.size)
                }
            } catch (_: Throwable) {
            } finally {
                try {
                    track.stop()
                    track.release()
                } catch (_: Throwable) {}
            }
        }.apply {
            name = "AxolotlPcmAudio"
            isDaemon = true
            start()
        }
    }

    private fun stopAudioThread() {
        audioRunning = false
        try {
            audioThread?.join(350)
        } catch (_: InterruptedException) {}
        audioThread = null
    }

    private fun requestMaxDisplayMode() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val disp = display ?: return
            val bestMode = disp.supportedModes.maxByOrNull { it.refreshRate } ?: return
            peakRefreshHz = bestMode.refreshRate
            val lp: WindowManager.LayoutParams = window.attributes
            if (lp.preferredDisplayModeId != bestMode.modeId) {
                lp.preferredDisplayModeId = bestMode.modeId
                window.attributes = lp
            }
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            @Suppress("DEPRECATION")
            val disp = windowManager.defaultDisplay
            val bestMode = disp?.supportedModes?.maxByOrNull { it.refreshRate }
            if (bestMode != null) {
                peakRefreshHz = bestMode.refreshRate
                val lp = window.attributes
                lp.preferredDisplayModeId = bestMode.modeId
                window.attributes = lp
            }
        }
    }

    private fun configureHighRefreshRate(surfaceView: GLSurfaceView) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            surfaceView.holder.addCallback(object : SurfaceHolder.Callback {
                override fun surfaceCreated(holder: SurfaceHolder) {
                    applySurfaceFrameRate(holder.surface)
                }

                override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                    applySurfaceFrameRate(holder.surface)
                }

                override fun surfaceDestroyed(holder: SurfaceHolder) {}
            })
        }
    }

    private fun applySurfaceFrameRate(surface: Surface?) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R && surface != null && surface.isValid) {
            val targetHz = if (peakRefreshHz >= 60f) peakRefreshHz else 120f
            surface.setFrameRate(
                targetHz,
                Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE
            )
        }
    }

    private fun triggerHapticTick() {
        val vib = vibrator ?: return
        if (!vib.hasVibrator()) return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            vib.vibrate(VibrationEffect.createPredefined(VibrationEffect.EFFECT_TICK))
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            vib.vibrate(VibrationEffect.createOneShot(12L, 80))
        } else {
            @Suppress("DEPRECATION")
            vib.vibrate(12L)
        }
    }
}
