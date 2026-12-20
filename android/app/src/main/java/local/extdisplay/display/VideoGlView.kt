package local.extdisplay.display

import android.content.Context
import android.graphics.SurfaceTexture
import android.opengl.GLES11Ext
import android.opengl.GLES20
import android.opengl.GLSurfaceView
import android.util.Log
import android.view.Surface
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.atomic.AtomicBoolean
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

/** Draws a decoded frame as soon as it arrives, independently of the activity's UI frames. */
internal class VideoGlView(
    context: Context,
    private val onReady: (Surface) -> Unit,
    private val onFrame: () -> Unit,
) : GLSurfaceView(context), GLSurfaceView.Renderer {
    private val pending = AtomicBoolean(false)
    private val textureMatrix = FloatArray(16)
    private val vertices = ByteBuffer.allocateDirect(64).order(ByteOrder.nativeOrder()).asFloatBuffer()
        .put(floatArrayOf(-1f, -1f, 0f, 0f, 1f, -1f, 1f, 0f, -1f, 1f, 0f, 1f, 1f, 1f, 1f, 1f))
    private var texture: SurfaceTexture? = null
    @Volatile private var input: Surface? = null
    private var matrixLocation = 0
    private var hasFrame = false

    init {
        setEGLContextClientVersion(2)
        setEGLConfigChooser(8, 8, 8, 0, 0, 0)
        setRenderer(this)
        renderMode = RENDERMODE_WHEN_DIRTY
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        releaseInput()
        hasFrame = false
        pending.set(false)
        GLES20.glClearColor(0f, 0f, 0f, 1f)
        val program = GLES20.glCreateProgram()
        val vertexShader = compileShader(GLES20.GL_VERTEX_SHADER, """
            attribute vec2 aPosition;
            attribute vec2 aUv;
            uniform mat4 uTextureMatrix;
            varying vec2 vUv;
            void main() {
                gl_Position = vec4(aPosition, 0.0, 1.0);
                vUv = (uTextureMatrix * vec4(aUv, 0.0, 1.0)).xy;
            }
        """.trimIndent())
        val fragmentShader = compileShader(GLES20.GL_FRAGMENT_SHADER, """
            #extension GL_OES_EGL_image_external : require
            precision mediump float;
            uniform samplerExternalOES uVideo;
            varying vec2 vUv;
            void main() { gl_FragColor = texture2D(uVideo, vUv); }
        """.trimIndent())
        GLES20.glAttachShader(program, vertexShader)
        GLES20.glAttachShader(program, fragmentShader)
        GLES20.glLinkProgram(program)
        GLES20.glDeleteShader(vertexShader)
        GLES20.glDeleteShader(fragmentShader)
        val linked = IntArray(1)
        GLES20.glGetProgramiv(program, GLES20.GL_LINK_STATUS, linked, 0)
        if (linked[0] == 0) {
            Log.w("ExtDisplayRender", GLES20.glGetProgramInfoLog(program))
            GLES20.glDeleteProgram(program)
            return
        }
        GLES20.glUseProgram(program)
        matrixLocation = GLES20.glGetUniformLocation(program, "uTextureMatrix")
        for ((attribute, offset) in listOf("aPosition" to 0, "aUv" to 2)) {
            val location = GLES20.glGetAttribLocation(program, attribute)
            GLES20.glEnableVertexAttribArray(location)
            GLES20.glVertexAttribPointer(location, 2, GLES20.GL_FLOAT, false, 16, vertices.position(offset))
        }

        val ids = IntArray(1)
        GLES20.glGenTextures(1, ids, 0)
        val target = GLES11Ext.GL_TEXTURE_EXTERNAL_OES
        GLES20.glBindTexture(target, ids[0])
        GLES20.glTexParameteri(target, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR)
        GLES20.glTexParameteri(target, GLES20.GL_TEXTURE_MAG_FILTER, GLES20.GL_LINEAR)
        GLES20.glTexParameteri(target, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE)
        GLES20.glTexParameteri(target, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE)
        val source = SurfaceTexture(ids[0])
        source.setOnFrameAvailableListener {
            pending.set(true)
            requestRender()
        }
        texture = source
        val surface = Surface(source)
        input = surface
        post {
            if (input === surface && isAttachedToWindow) onReady(surface)
        }
    }

    override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
        GLES20.glViewport(0, 0, width, height)
    }

    override fun onDrawFrame(gl: GL10?) {
        val source = texture ?: return
        val fresh = pending.getAndSet(false)
        if (fresh) {
            source.updateTexImage()
            source.getTransformMatrix(textureMatrix)
            hasFrame = true
        }
        if (hasFrame) {
            GLES20.glUniformMatrix4fv(matrixLocation, 1, false, textureMatrix, 0)
            GLES20.glDrawArrays(GLES20.GL_TRIANGLE_STRIP, 0, 4)
            if (fresh) onFrame()
        } else {
            GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT)
        }
    }

    override fun onDetachedFromWindow() {
        super.onDetachedFromWindow()
        releaseInput()
    }

    private fun releaseInput() {
        input?.release()
        input = null
        texture?.release()
        texture = null
    }

    private fun compileShader(type: Int, source: String): Int {
        val shader = GLES20.glCreateShader(type)
        GLES20.glShaderSource(shader, source)
        GLES20.glCompileShader(shader)
        return shader
    }
}
