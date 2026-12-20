package local.extdisplay.display

import android.app.Activity
import android.graphics.Color
import android.os.Build
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.TextView
import local.extdisplay.transport.VideoMode

/** Fullscreen display surface with a short-lived status line. */
class DisplayActivity : Activity() {
    private lateinit var surface: DisplaySurface
    private lateinit var status: TextView
    private var statusUntil = 0L

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        window.setFormat(android.graphics.PixelFormat.RGBA_8888)
        val root = FrameLayout(this)
        root.setBackgroundColor(Color.BLACK)
        surface = DisplaySurface(this)
        root.addView(surface, FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
            Gravity.CENTER))
        status = TextView(this).apply {
            setTextColor(Color.WHITE)
            setBackgroundColor(0x99000000.toInt())
            textSize = 14f
            setPadding(16, 8, 16, 8)
        }
        root.addView(status, FrameLayout.LayoutParams(
            FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT,
            Gravity.TOP or Gravity.START))
        setContentView(root)
        applyImmersive()
        statusUntil = 0L
        showStatus("连接中")
        KeepAliveService.ensureRunning(this)
        ClientService.start(this)
    }

    override fun onNewIntent(intent: android.content.Intent?) {
        super.onNewIntent(intent)
        // New connection details require a fresh pairing attempt.
        showStatus("连接中")
        KeepAliveService.ensureRunning(this)
        ClientService.restart(this)
    }

    override fun onResume() {
        super.onResume()
        applyImmersive()
    }

    override fun onDestroy() {
        ClientService.stop(this)
        super.onDestroy()
    }

    private fun applyImmersive() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.insetsController?.let { controller ->
                controller.hide(android.view.WindowInsets.Type.statusBars() or
                    android.view.WindowInsets.Type.navigationBars())
                controller.systemBarsBehavior =
                    android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                or View.SYSTEM_UI_FLAG_FULLSCREEN or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION)
        }
    }

    fun findSurface(mode: VideoMode, callback: (android.view.Surface) -> Unit) {
        surface.setVideoSize(mode.width, mode.height)
        surface.whenReady(mode.fps, callback)
    }

    fun textureFrames(): Long = surface.textureFrames

    /**
     * Clears the last decoded frame and shows a status line. The specification requires the phone
     * not to keep showing a stale desktop image once the stream is known to be gone.
     */
    fun showDisconnected(reason: String) {
        runOnUiThread {
            surface.clearToBackground()
            status.text = reason
            status.visibility = View.VISIBLE
            statusUntil = Long.MAX_VALUE
        }
    }

    fun showStatus(text: String) {
        runOnUiThread {
            status.text = text
            status.visibility = View.VISIBLE
            statusUntil = android.os.SystemClock.uptimeMillis() + 3_000
            status.postDelayed({
                if (android.os.SystemClock.uptimeMillis() >= statusUntil) {
                    status.visibility = View.GONE
                }
            }, 3_000)
        }
    }

    /** Shows a transient status line; the specification hides it three seconds after success. */
    fun showStream(text: String) {
        runOnUiThread {
            status.text = text
            status.visibility = View.VISIBLE
            statusUntil = android.os.SystemClock.uptimeMillis() + 3_000
            status.postDelayed({
                if (android.os.SystemClock.uptimeMillis() >= statusUntil) {
                    status.visibility = View.GONE
                }
            }, 3_000)
        }
    }

    fun hideStatus() {
        runOnUiThread {
            status.visibility = View.GONE
            statusUntil = 0L
        }
    }
}
