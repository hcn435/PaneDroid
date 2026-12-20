package local.extdisplay.display

import android.content.Context
import android.graphics.PixelFormat
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.widget.FrameLayout

/** Hosts the decoder output at the negotiated aspect ratio. */
class DisplaySurface(context: Context) : FrameLayout(context) {
    private var output: View? = null
    private var currentSurface: Surface? = null
    private var onReady: ((Surface) -> Unit)? = null
    private var videoWidth = 0
    private var videoHeight = 0
    private var textureOutput = false

    @Volatile var textureFrames: Long = 0
        private set

    fun whenReady(fps: Int, callback: (Surface) -> Unit) {
        val useTexture = fps == 60
        if (output == null || useTexture != textureOutput) {
            clearToBackground()
            textureOutput = useTexture
            val view = if (useTexture) VideoGlView(context, ::publish) { textureFrames++ } else makeSurfaceView()
            output = view
            addView(view, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        }
        val surface = currentSurface
        if (surface != null && surface.isValid) callback(surface) else onReady = callback
    }

    private fun makeSurfaceView(): SurfaceView = SurfaceView(context).apply {
        holder.setFormat(PixelFormat.RGBA_8888)
        holder.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(holder: SurfaceHolder) {
                if (output === this@apply) publish(holder.surface)
            }

            override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) = Unit

            override fun surfaceDestroyed(holder: SurfaceHolder) {
                if (output === this@apply) currentSurface = null
            }
        })
    }

    private fun publish(surface: Surface) {
        currentSurface = surface
        val callback = onReady
        onReady = null
        callback?.invoke(surface)
    }

    fun setVideoSize(width: Int, height: Int) {
        if (width <= 0 || height <= 0 || (width == videoWidth && height == videoHeight)) return
        videoWidth = width
        videoHeight = height
        requestLayout()
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val availableWidth = MeasureSpec.getSize(widthMeasureSpec)
        val availableHeight = MeasureSpec.getSize(heightMeasureSpec)
        if (videoWidth <= 0 || videoHeight <= 0 || availableWidth <= 0 || availableHeight <= 0) {
            super.onMeasure(widthMeasureSpec, heightMeasureSpec)
            return
        }
        val scale = minOf(availableWidth.toFloat() / videoWidth, availableHeight.toFloat() / videoHeight)
        super.onMeasure(
            MeasureSpec.makeMeasureSpec((videoWidth * scale).toInt(), MeasureSpec.EXACTLY),
            MeasureSpec.makeMeasureSpec((videoHeight * scale).toInt(), MeasureSpec.EXACTLY))
    }

    fun clearToBackground() {
        val view = output
        output = null
        currentSurface = null
        onReady = null
        if (view != null) removeView(view)
    }
}
