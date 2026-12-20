package local.extdisplay.transport

import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.NetworkInterface
import java.net.SocketTimeoutException

/** What the PC reports when it answers a discovery probe. */
data class DiscoveredHost(
    val address: String,
    val port: Int,
)

/**
 * Finds the PC on the local network so the user never has to type an address.
 *
 * The probe is a fixed marker broadcast to the discovery port; the PC replies with its address and
 * stream port. There is no certificate to exchange, so the reply has no fingerprint field - expecting
 * one made every answer look malformed and left discovery silently broken.
 */
object Discovery {
    private const val probe = "EXTDISPLAY-DISCOVER-2"
    private const val replyPrefix = "EXTDISPLAY-HERE-2"
    private const val defaultPort = 27184

    /**
     * Broadcasts a probe and returns the first reply, or null when nothing answers in time.
     * A subnet broadcast is also sent because some access points drop the limited broadcast.
     */
    fun find(timeoutMs: Int = 3_000, port: Int = defaultPort): DiscoveredHost? {
        val deadline = System.currentTimeMillis() + timeoutMs
        DatagramSocket().use { socket ->
            socket.broadcast = true
            socket.soTimeout = 400
            val payload = probe.toByteArray(Charsets.US_ASCII)
            val targets = linkedSetOf(InetAddress.getByName("255.255.255.255"))
            for (network in runCatching { NetworkInterface.getNetworkInterfaces()?.toList().orEmpty() }
                .getOrDefault(emptyList())) {
                if (!runCatching { network.isUp && !network.isLoopback }.getOrDefault(false)) continue
                network.interfaceAddresses.mapNotNullTo(targets) { it.broadcast }
            }
            for (target in targets) {
                try {
                    socket.send(DatagramPacket(payload, payload.size, target, port))
                } catch (_: Exception) {
                    // A blocked broadcast on one interface must not stop the others.
                }
            }
            val buffer = ByteArray(512)
            while (System.currentTimeMillis() < deadline) {
                val packet = DatagramPacket(buffer, buffer.size)
                try {
                    socket.receive(packet)
                } catch (_: SocketTimeoutException) {
                    continue
                } catch (_: Exception) {
                    return null
                }
                val text = String(packet.data, 0, packet.length, Charsets.US_ASCII).trim()
                parseReply(text)?.let { return it }
            }
        }
        return null
    }

    private fun parseReply(text: String): DiscoveredHost? {
        val parts = text.split(' ')
        if (parts.size < 3 || parts[0] != replyPrefix) return null
        val port = parts[2].toIntOrNull() ?: return null
        if (port !in 1..65535) return null
        val address = parts[1]
        if (address.isBlank()) return null
        return DiscoveredHost(address, port)
    }
}
