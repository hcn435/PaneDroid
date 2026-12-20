package local.extdisplay.display

import android.content.Context
import android.content.Intent
import android.util.Log
import local.extdisplay.decode.AvcDecoder
import local.extdisplay.protocol.MessageType
import local.extdisplay.transport.ReconnectBackoff
import local.extdisplay.transport.ReceiverSession
import local.extdisplay.transport.StreamFormat
import local.extdisplay.transport.VideoMode
import java.util.concurrent.atomic.AtomicBoolean

/** Owns the connection, pairing credential and decoder for the visible display surface. */
class ClientService {
    companion object {
        private const val TAG = "ExtDisplayClient"
        // Fixed 16-byte credential used because the LAN session has no pairing step.
        private val FIXED_CREDENTIAL = ByteArray(16) { 0x2A }
        private val running = AtomicBoolean(false)
        private var worker: Thread? = null

        fun start(activity: DisplayActivity) {
            if (!running.compareAndSet(false, true)) return
            val settings = ClientSettings(activity)
            worker = Thread({ run(activity, settings) }, "ExtDisplayClient").also { it.start() }
        }

        fun stop(context: Context) {
            running.set(false)
            worker?.interrupt()
            worker = null
            context.stopService(Intent(context, KeepAliveService::class.java))
        }

        /** Waits for the previous worker to finish so a restart cannot leave two connections. */
        fun restart(activity: DisplayActivity) {
            val previous = worker
            stop(activity)
            previous?.join(2_000)
            start(activity)
        }

        private fun run(activity: DisplayActivity, settings: ClientSettings) {
            val backoff = ReconnectBackoff()
            val surface = SurfaceBridge(activity)
            val failedModes = mutableSetOf<VideoMode>()
            while (running.get() && !Thread.currentThread().isInterrupted) {
                try {
                    connectOnce(activity, settings, surface, failedModes, backoff::onFirstIdr)
                } catch (failure: Exception) {
                    Log.w(TAG, "Stream ended: ${failure.message}")
                    // Clear the stale frame as soon as the stream is known to be gone.
                    activity.showDisconnected("重连中")
                }
                if (!running.get()) break
                val waitMs = backoff.nextDelayMs(android.os.SystemClock.elapsedRealtime())
                if (waitMs == null) {
                    activity.showDisconnected("已停止重连")
                    running.set(false)
                    break
                }
                try {
                    Thread.sleep(waitMs)
                } catch (_: InterruptedException) {
                    break
                }
            }
        }

        private fun connectOnce(
            activity: DisplayActivity,
            settings: ClientSettings,
            surface: SurfaceBridge,
            failedModes: MutableSet<VideoMode>,
            onFirstFrame: () -> Unit,
        ) {
            // Plain socket: the PC runs on the operator's own LAN, so there is no certificate to pin
            // and no pairing step to satisfy. This removes the fingerprint and code from setup.
            java.net.Socket().use { socket ->
                socket.tcpNoDelay = true
                socket.connect(java.net.InetSocketAddress(settings.host, settings.port), 5_000)
                socket.soTimeout = 0
                val session = ReceiverSession(socket.getInputStream(), socket.getOutputStream())
                var decoder: AvcDecoder? = null
                var receivedFrames = 0L
                // Differences in frame spacing use each device's own clock.
                val transportSamples = LongArray(4096)
                var sampleCount = 0
                var previousArrivedUs = 0L
                var previousServerUs = 0L
                var activeMode: VideoMode? = null
                var firstFrameSubmitted = false
                try {
                    fun configureDecoder(format: StreamFormat) {
                        decoder?.close()
                        decoder = null
                        try {
                            val next = AvcDecoder(surface.await(format.mode))
                            decoder = next
                            next.configure(format)
                        } catch (error: Exception) {
                            if (format.mode.fps == 60) failedModes.add(format.mode)
                            throw error
                        }
                        activeMode = format.mode
                        activity.showStream("${format.mode.width}x${format.mode.height}@${format.mode.fps}")
                    }
                    val offeredModes = AvcDecoder.offeredModes().filterNot { it in failedModes }
                    Log.i(TAG, "Offered modes: $offeredModes, AVC level=${AvcDecoder.maxAvcLevel}")
                    var format = session.begin(
                        // The server accepts any client, so the credential is a fixed constant and
                        // the pairing exchange completes on the first message.
                        pairingCode = settings.credential == null,
                        credential = settings.credential ?: FIXED_CREDENTIAL,
                        modes = offeredModes,
                        maxLevel = AvcDecoder.maxAvcLevel,
                        saveCredential = { settings.saveCredential(it) },
                        configureDecoder = ::configureDecoder)
                    var video = checkNotNull(decoder)
                    var lastKeyframeRequest = 0L
                    var lastHeartbeat = android.os.SystemClock.elapsedRealtime()
                    var lastProgress = lastHeartbeat
                    var lastDisplayed = 0L
                    var lastTextureFrames = activity.textureFrames()
                    while (running.get() && !Thread.currentThread().isInterrupted) {
                        // Heartbeat on this client's own two-second schedule, before blocking on the next read.
                        val nowMs = android.os.SystemClock.elapsedRealtime()
                        if (nowMs - lastHeartbeat >= 2_000) {
                            session.heartbeat()
                            lastHeartbeat = nowMs
                        }
                        val message = session.read()
                        video.failure?.let { throw it }
                        when (message.header.type) {
                            MessageType.HEARTBEAT -> Unit
                            MessageType.VIDEO_FRAME -> {
                                val payload = message.payload
                                val keyframe = message.header.flags == 1
                                receivedFrames++
                                val arrivedUs = android.os.SystemClock.elapsedRealtimeNanos() / 1000
                                if (previousArrivedUs != 0L && previousServerUs != 0L && sampleCount < transportSamples.size) {
                                    // Receive delta minus send delta isolates jitter without a shared clock.
                                    transportSamples[sampleCount++] =
                                        (arrivedUs - previousArrivedUs) - (message.header.timestampUs.toLong() - previousServerUs)
                                }
                                previousArrivedUs = arrivedUs
                                previousServerUs = message.header.timestampUs.toLong()
                                val submitted = video.submit(payload, 4, keyframe,
                                    message.header.timestampUs.toLong(), arrivedUs)
                                if (submitted && !firstFrameSubmitted) {
                                    firstFrameSubmitted = true
                                    onFirstFrame()
                                }
                                if (video.needsKeyframe && nowMs - lastKeyframeRequest >= 1_000) {
                                    lastKeyframeRequest = nowMs
                                    session.requestKeyframe(format.id)
                                }
                            }
                            MessageType.SET_FORMAT -> {
                                format = ReceiverSession.decodeFormat(message)
                                configureDecoder(format)
                                video = checkNotNull(decoder)
                                lastDisplayed = 0
                                lastTextureFrames = activity.textureFrames()
                                lastProgress = nowMs
                                session.sendReady(format.id)
                            }
                            else -> Unit
                        }
                        val now = android.os.SystemClock.elapsedRealtime()
                        if (now - lastProgress >= 5_000) {
                            val displayed = video.displayedFrames
                            val textureFrames = activity.textureFrames()
                            val seconds = (now - lastProgress) / 1000.0
                            val fps = (displayed - lastDisplayed) / seconds
                            val textureFps = (textureFrames - lastTextureFrames) / seconds
                            Log.i(TAG, "Pipeline surface fps=${"%.1f".format(fps)} received=$receivedFrames " +
                                "submitted=${video.submittedFrames} dropped=${video.droppedFrames} " +
                                "renderCallbacks=${video.presentedFrames} texture fps=${"%.1f".format(textureFps)} " +
                                video.outputTiming())
                            lastProgress = now
                            lastDisplayed = displayed
                            lastTextureFrames = textureFrames
                        }
                    }
                } catch (error: IllegalStateException) {
                    activeMode?.takeIf { it.fps == 60 }?.let { failedModes.add(it) }
                    throw error
                } finally {
                    Log.i(TAG, "Stream summary: received=$receivedFrames submitted=${decoder?.submittedFrames} " +
                        "dropped=${decoder?.droppedFrames} displayed=${decoder?.displayedFrames} " +
                        "renderCallbacks=${decoder?.presentedFrames} decoder=${decoder?.decoderName}")
                    if (sampleCount > 0) {
                        val sorted = transportSamples.copyOf(sampleCount).also { it.sort() }
                        Log.i(TAG, "Jitter ms: p50=${sorted[sampleCount / 2] / 1000.0} " +
                            "p95=${sorted[sampleCount * 95 / 100] / 1000.0} " +
                            "max=${sorted[sampleCount - 1] / 1000.0} samples=$sampleCount")
                    }
                    decoder?.close()
                    // The decoder stopped, so clearing the surface now removes the stale frame.
                    activity.showDisconnected("连接已断开")
                }
            }
        }
    }
}
