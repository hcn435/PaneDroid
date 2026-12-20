package local.extdisplay.display

import android.view.Surface
import local.extdisplay.transport.VideoMode
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

/** Supplies the display surface to the network thread without touching the UI thread. */
class SurfaceBridge(private val activity: DisplayActivity) {
    fun await(mode: VideoMode): Surface {
        // Clearing a SurfaceView on disconnect can destroy its Surface. Each connection waits for
        // the currently visible view to supply a fresh one.
        val latch = CountDownLatch(1)
        var surface: Surface? = null
        activity.runOnUiThread {
            activity.findSurface(mode) { ready ->
                surface = ready
                latch.countDown()
            }
        }
        if (!latch.await(5, TimeUnit.SECONDS)) throw IllegalStateException("The display surface is not ready")
        return surface?.takeIf { it.isValid } ?: throw IllegalStateException("The display surface was destroyed")
    }
}
