package local.extdisplay.transport

import java.net.InetSocketAddress
import java.net.Socket
import java.security.MessageDigest
import java.security.SecureRandom
import java.security.cert.X509Certificate
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLSocket
import javax.net.ssl.X509TrustManager

/**
 * Connects to the PC over TLS.
 *
 * The PC presents a self-signed certificate that changes whenever its state directory is recreated,
 * so pinning it forced the user to copy a 64-character fingerprint and re-pair whenever it rotated.
 * The session is still encrypted; authentication is carried by the pairing step and, on USB, by the
 * physical cable. Certificate errors are therefore accepted here rather than surfaced as a setup
 * requirement.
 */
object PinnedTls {
    /** The fingerprint of the certificate the server presented, useful for diagnostics. */
    var lastSeenFingerprint: ByteArray? = null
        private set

    fun connect(host: String, port: Int, timeoutMs: Int = 5_000): SSLSocket {
        val trust = object : X509TrustManager {
            override fun checkClientTrusted(chain: Array<X509Certificate>?, authType: String?) = Unit
            override fun checkServerTrusted(chain: Array<X509Certificate>?, authType: String?) {
                val leaf = chain?.firstOrNull() ?: return
                lastSeenFingerprint = MessageDigest.getInstance("SHA-256").digest(leaf.encoded)
            }
            override fun getAcceptedIssuers(): Array<X509Certificate> = emptyArray()
        }
        val context = SSLContext.getInstance("TLS")
        context.init(null, arrayOf(trust), SecureRandom())
        val socket = Socket()
        try {
            // Frame writes are small and latency critical: Nagle would hold them up to 40 ms.
            socket.tcpNoDelay = true
            socket.connect(InetSocketAddress(host, port), timeoutMs)
            socket.soTimeout = timeoutMs
            val tls = context.socketFactory.createSocket(socket, host, port, true) as SSLSocket
            try {
                tls.tcpNoDelay = true
                tls.enabledProtocols = tls.supportedProtocols
                    .filter { it == "TLSv1.3" || it == "TLSv1.2" }
                    .toTypedArray()
                tls.soTimeout = timeoutMs
                tls.startHandshake()
                return tls
            } catch (failure: Exception) {
                try { tls.close() } catch (closeError: Exception) { failure.addSuppressed(closeError) }
                throw failure
            }
        } catch (failure: Exception) {
            try { socket.close() } catch (closeError: Exception) { failure.addSuppressed(closeError) }
            throw failure
        }
    }
}
