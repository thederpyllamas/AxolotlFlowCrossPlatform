package com.axolotlflow.game

import android.app.Activity
import android.content.Context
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
import android.view.View
import android.view.WindowManager
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class AndroidLauncher : Activity() {
    private lateinit var glView: GLSurfaceView
    private lateinit var nativeApp: NativeApp

    private var vibrator: Vibrator? = null
    private var peakRefreshHz: Float = 60f
    private var surfaceReady = false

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

    private fun drainTouchesOnGlThread() {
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
        nativeApp = NativeApp(this) { triggerHapticTick() }

        glView = object : GLSurfaceView(this) {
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
                    surfaceReady = true
                    nativeApp.nativeCreate(
                        assets,
                        glView.width.coerceAtLeast(1),
                        glView.height.coerceAtLeast(1),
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
                    drainTouchesOnGlThread()
                    nativeApp.nativeRender(dt)
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }

        setContentView(glView)
        configureHighRefreshRate(glView)
        applyImmersiveUi()
    }

    override fun onResume() {
        super.onResume()
        requestMaxDisplayMode()
        applyImmersiveUi()
        glView.onResume()
        if (surfaceReady) {
            glView.queueEvent { nativeApp.nativeResume() }
        }
        startAudioThread()
    }

    override fun onPause() {
        stopAudioThread()
        if (surfaceReady) {
            glView.queueEvent { nativeApp.nativePause() }
        }
        glView.onPause()
        super.onPause()
    }

    override fun onDestroy() {
        stopAudioThread()
        if (surfaceReady) {
            glView.queueEvent { nativeApp.nativeDestroy() }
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
