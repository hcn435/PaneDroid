package local.extdisplay.probe;

import android.app.Activity;
import android.content.res.AssetFileDescriptor;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;
import android.view.PixelCopy;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaExtractor;
import android.media.MediaFormat;

import java.nio.ByteBuffer;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicReference;

public final class DecodeActivity extends Activity implements SurfaceHolder.Callback {
    private static final String TAG = "ExtDisplayAVC";
    private volatile Thread worker;
    private SurfaceView preview;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        preview = new SurfaceView(this);
        setContentView(preview);
        preview.getHolder().addCallback(this);
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        Thread previous = worker;
        if (previous != null) {
            previous.interrupt();
        }
        Thread next = new Thread(() -> decode(holder.getSurface()), "AVC probe");
        worker = next;
        next.start();
    }

    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) { }

    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        Thread running = worker;
        if (running != null) {
            running.interrupt();
        }
    }

    private void decode(Surface surface) {
        HandlerThread callbacks = new HandlerThread("AVC render callbacks");
        callbacks.start();
        Handler callbackHandler = new Handler(callbacks.getLooper());
        MediaExtractor extractor = new MediaExtractor();
        MediaCodec codec = null;
        try (AssetFileDescriptor clip = getAssets().openFd("phase0-avc.mp4")) {
            extractor.setDataSource(clip.getFileDescriptor(), clip.getStartOffset(), clip.getLength());
            MediaFormat format = selectAvcTrack(extractor);
            String decoderName = selectHardwareDecoder(format);
            codec = MediaCodec.createByCodecName(decoderName);
            codec.configure(format, surface, null, 0);
            AtomicInteger rendered = new AtomicInteger();
            codec.setOnFrameRenderedListener((decoder, presentationTimeUs, renderedNanos) ->
                rendered.incrementAndGet(), callbackHandler);
            codec.start();
            Log.i(TAG, "Decoder=" + decoderName + " hardware=" + codec.getCodecInfo().isHardwareAccelerated());
            int frames = 0;
            int earlyLuma = -1;
            boolean inputEnded = false;
            boolean outputEnded = false;
            MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
            long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(15);
            long renderStartNanos = 0;
            long firstPresentationUs = 0;
            while (!outputEnded) {
                if (Thread.interrupted() || System.nanoTime() >= deadline) {
                    throw new InterruptedException("Surface closed or probe timed out");
                }
                if (!inputEnded) {
                    int input = codec.dequeueInputBuffer(5_000);
                    if (input >= 0) {
                        ByteBuffer data = codec.getInputBuffer(input);
                        int size = extractor.readSampleData(data, 0);
                        inputEnded = size < 0;
                        codec.queueInputBuffer(input, 0, inputEnded ? 0 : size,
                            inputEnded ? 0 : extractor.getSampleTime(),
                            inputEnded ? MediaCodec.BUFFER_FLAG_END_OF_STREAM : 0);
                        if (!inputEnded) {
                            extractor.advance();
                        }
                    }
                }
                int output = codec.dequeueOutputBuffer(info, 5_000);
                if (output >= 0) {
                    boolean displayFrame = info.size > 0;
                    outputEnded = (info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0;
                    if (!displayFrame) {
                        codec.releaseOutputBuffer(output, false);
                        continue;
                    }
                    if (frames == 0) {
                        firstPresentationUs = info.presentationTimeUs;
                        renderStartNanos = System.nanoTime();
                    }
                    long renderAt = renderStartNanos
                        + TimeUnit.MICROSECONDS.toNanos(info.presentationTimeUs - firstPresentationUs);
                    long delay = renderAt - System.nanoTime();
                    if (delay > 0) {
                        TimeUnit.NANOSECONDS.sleep(delay);
                    }
                    codec.releaseOutputBuffer(output, true);
                    if (++frames == 30) {
                        earlyLuma = sampleLuma(callbackHandler);
                    }
                }
            }
            int lateLuma = sampleLuma(callbackHandler);
            if (frames != 120 || rendered.get() < 60 || earlyLuma < 0 || lateLuma - earlyLuma < 80) {
                throw new IllegalStateException("Unexpected output: decoded=" + frames + " rendered=" + rendered.get()
                    + " early=" + earlyLuma + " late=" + lateLuma);
            }
            Log.i(TAG, "PASS decoded=" + frames + " rendered=" + rendered.get()
                + " early=" + earlyLuma + " late=" + lateLuma);
        } catch (Exception failure) {
            Log.e(TAG, "FAIL", failure);
        } finally {
            try {
                if (codec != null) {
                    codec.release();
                }
            } finally {
                extractor.release();
                callbacks.quitSafely();
            }
        }
    }

    private int sampleLuma(Handler callbackHandler) throws InterruptedException {
        Thread.sleep(100);
        Bitmap pixels = Bitmap.createBitmap(16, 16, Bitmap.Config.ARGB_8888);
        CountDownLatch ready = new CountDownLatch(1);
        AtomicReference<Integer> luma = new AtomicReference<>();
        PixelCopy.request(preview, pixels, result -> {
            try {
                if (result == PixelCopy.SUCCESS) {
                    luma.set((pixels.getPixel(8, 8) >> 16) & 0xff);
                }
            } finally {
                pixels.recycle();
                ready.countDown();
            }
        }, callbackHandler);
        if (!ready.await(2, TimeUnit.SECONDS) || luma.get() == null) {
            throw new IllegalStateException("SurfaceView PixelCopy failed");
        }
        return luma.get();
    }

    private static MediaFormat selectAvcTrack(MediaExtractor extractor) {
        for (int index = 0; index < extractor.getTrackCount(); index++) {
            MediaFormat format = extractor.getTrackFormat(index);
            if (MediaFormat.MIMETYPE_VIDEO_AVC.equals(format.getString(MediaFormat.KEY_MIME))) {
                extractor.selectTrack(index);
                return format;
            }
        }
        throw new IllegalArgumentException("Sample has no AVC video track");
    }

    private static String selectHardwareDecoder(MediaFormat format) {
        for (MediaCodecInfo candidate : new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos()) {
            if (candidate.isEncoder() || !candidate.isHardwareAccelerated() || candidate.isAlias()) {
                continue;
            }
            for (String mime : candidate.getSupportedTypes()) {
                if (mime.equalsIgnoreCase(MediaFormat.MIMETYPE_VIDEO_AVC)
                        && candidate.getCapabilitiesForType(mime).isFormatSupported(format)) {
                    return candidate.getName();
                }
            }
        }
        throw new IllegalStateException("No hardware AVC decoder supports the sample format");
    }
}
