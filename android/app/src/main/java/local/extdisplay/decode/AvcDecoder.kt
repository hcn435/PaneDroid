package local.extdisplay.decode

import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaFormat
import android.os.Build
import android.os.Handler
import android.os.HandlerThread
import android.os.SystemClock
import android.view.Surface
import local.extdisplay.transport.StreamFormat
import local.extdisplay.transport.VideoMode
import java.nio.ByteBuffer
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

/** Hardware H.264 decoder with output callbacks independent of the socket reader. */
class AvcDecoder(private val surface: Surface) : AutoCloseable {
    private val callbackThread = HandlerThread("ExtDisplayDecode").apply { start() }
    private val callbackHandler = Handler(callbackThread.looper)
    private val lifecycleLock = Any()
    private val inputBuffers = LinkedBlockingQueue<Int>()
    private val arrivals = LinkedHashMap<Long, Long>()

    @Volatile private var codec: MediaCodec? = null
    @Volatile var failure: IllegalStateException? = null
        private set
    @Volatile var displayedFrames: Long = 0
        private set
    @Volatile var presentedFrames: Long = 0
        private set

    var decoderName: String = ""
        private set
    var needsKeyframe: Boolean = true
        private set
    var droppedFrames: Long = 0
        private set
    var submittedFrames: Long = 0
        private set

    private var outputSamples = 0L
    private var outputTotalUs = 0L
    private var outputMaxUs = 0L

    fun configure(format: StreamFormat) {
        releaseCodec()
        val mediaFormat = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC,
            format.mode.width, format.mode.height)
        mediaFormat.setInteger(MediaFormat.KEY_FRAME_RATE, format.mode.fps)
        mediaFormat.setByteBuffer("csd-0", annexB(format.sps))
        mediaFormat.setByteBuffer("csd-1", annexB(format.pps))
        val selected = hardwareDecoders.firstOrNull { (_, capabilities) ->
            capabilities.isFormatSupported(mediaFormat) && supportsMode(capabilities, format.mode) &&
                (format.sps.size < 4 || (format.sps[3].toInt() and 0xff) <= 41 || supportsLevel42(capabilities))
        } ?: throw IllegalStateException("No hardware AVC decoder supports the negotiated format")
        decoderName = selected.first
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R &&
            selected.second.isFeatureSupported(MediaCodecInfo.CodecCapabilities.FEATURE_LowLatency)) {
            mediaFormat.setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
        }
        val instance = MediaCodec.createByCodecName(decoderName)
        try {
            instance.setCallback(callback, callbackHandler)
            instance.setOnFrameRenderedListener({ current, _, _ ->
                if (codec === current) presentedFrames++
            }, callbackHandler)
            instance.configure(mediaFormat, surface, null, 0)
            failure = null
            needsKeyframe = true
            codec = instance
            instance.start()
        } catch (error: Exception) {
            synchronized(lifecycleLock) { codec = null }
            instance.release()
            throw error
        }
    }

    fun submit(payload: ByteArray, offset: Int, isKeyframe: Boolean, timestampUs: Long, arrivalUs: Long): Boolean {
        val instance = checkNotNull(codec)
        failure?.let { throw it }
        if (needsKeyframe && !isKeyframe) return dropFrame()
        // Queue only into a codec-owned input buffer. A software frame queue would increase latency.
        val index = inputBuffers.poll(1, TimeUnit.MILLISECONDS) ?: return dropFrame()
        val buffer = checkNotNull(instance.getInputBuffer(index))
        val size = payload.size - offset
        if (buffer.capacity() < size) {
            instance.queueInputBuffer(index, 0, 0, timestampUs, 0)
            return dropFrame()
        }
        buffer.clear()
        buffer.put(payload, offset, size)
        synchronized(arrivals) {
            if (arrivals.size == 64) arrivals.remove(arrivals.keys.first())
            arrivals[timestampUs] = arrivalUs
        }
        instance.queueInputBuffer(index, 0, size, timestampUs, 0)
        needsKeyframe = false
        submittedFrames++
        return true
    }

    private fun dropFrame(): Boolean {
        // Later AVC frames can depend on the dropped one. Resume on the next IDR.
        needsKeyframe = true
        droppedFrames++
        return false
    }

    fun outputTiming(): String = synchronized(arrivals) {
        val meanMs = if (outputSamples == 0L) 0.0 else outputTotalUs / (1000.0 * outputSamples)
        "receive-to-surface mean/max ms=${"%.2f".format(meanMs)}/${outputMaxUs / 1000.0} samples=$outputSamples"
    }

    override fun close() {
        try {
            releaseCodec()
        } finally {
            callbackThread.quitSafely()
        }
    }

    private fun releaseCodec() {
        val previous = synchronized(lifecycleLock) {
            codec.also {
                codec = null
                inputBuffers.clear()
            }
        }
        if (previous != null) {
            try {
                previous.stop()
            } catch (_: IllegalStateException) {
            } finally {
                previous.release()
            }
        }
        synchronized(arrivals) { arrivals.clear() }
    }

    private val callback = object : MediaCodec.Callback() {
        override fun onInputBufferAvailable(instance: MediaCodec, index: Int) {
            synchronized(lifecycleLock) {
                if (codec === instance) inputBuffers.add(index)
            }
        }

        override fun onOutputBufferAvailable(instance: MediaCodec, index: Int, info: MediaCodec.BufferInfo) {
            synchronized(lifecycleLock) {
                if (codec !== instance) return
                try {
                    val render = info.size > 0 && info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0
                    if (render) {
                        instance.releaseOutputBuffer(index, true)
                        displayedFrames++
                        synchronized(arrivals) {
                            arrivals.remove(info.presentationTimeUs)?.let { arrivalUs ->
                                val elapsedUs = SystemClock.elapsedRealtimeNanos() / 1_000 - arrivalUs
                                outputSamples++
                                outputTotalUs += elapsedUs
                                outputMaxUs = maxOf(outputMaxUs, elapsedUs)
                            }
                        }
                    } else {
                        instance.releaseOutputBuffer(index, false)
                    }
                } catch (error: IllegalStateException) {
                    failure = error
                }
            }
        }

        override fun onOutputFormatChanged(instance: MediaCodec, format: MediaFormat) = Unit

        override fun onError(instance: MediaCodec, error: MediaCodec.CodecException) {
            synchronized(lifecycleLock) {
                if (codec === instance) failure = error
            }
        }
    }

    private fun annexB(nal: ByteArray): ByteBuffer =
        ByteBuffer.allocate(nal.size + 4).apply {
            putInt(1)
            put(nal)
            flip()
        }

    companion object {
        private val hardwareDecoders by lazy {
            MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.mapNotNull { candidate ->
                if (candidate.isEncoder || candidate.isAlias || !candidate.isHardwareAccelerated) return@mapNotNull null
                val mime = candidate.supportedTypes.firstOrNull {
                    it.equals(MediaFormat.MIMETYPE_VIDEO_AVC, ignoreCase = true)
                } ?: return@mapNotNull null
                candidate.name to candidate.getCapabilitiesForType(mime)
            }
        }

        val maxAvcLevel: Int get() = if (hardwareDecoders.any { supportsLevel42(it.second) }) 42 else 41

        fun offeredModes(): List<VideoMode> = buildList {
            add(VideoMode(1920, 1080, 30))
            for (mode in listOf(VideoMode(1280, 720, 60), VideoMode(1920, 1080, 60))) {
                if (hardwareDecoders.any { supportsMode(it.second, mode) }) add(mode)
            }
        }

        private fun supportsMode(capabilities: MediaCodecInfo.CodecCapabilities, mode: VideoMode): Boolean =
            mode.fps == 30 || (capabilities.videoCapabilities.areSizeAndRateSupported(
                mode.width, mode.height, mode.fps.toDouble()) &&
                (mode.height < 1080 || supportsLevel42(capabilities)))

        private fun supportsLevel42(capabilities: MediaCodecInfo.CodecCapabilities): Boolean =
            capabilities.profileLevels.any {
                it.level >= MediaCodecInfo.CodecProfileLevel.AVCLevel42 &&
                    (it.profile == MediaCodecInfo.CodecProfileLevel.AVCProfileBaseline ||
                     it.profile == MediaCodecInfo.CodecProfileLevel.AVCProfileConstrainedBaseline)
            }
    }
}
