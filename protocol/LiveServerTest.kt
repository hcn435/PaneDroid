package local.extdisplay.protocol

import java.io.File
import java.security.MessageDigest
import java.util.concurrent.atomic.AtomicLong
import local.extdisplay.transport.PinnedTls
import local.extdisplay.transport.ReceiverSession
import local.extdisplay.transport.VideoMode

fun main(args: Array<String>) {
    check(args.size == 4)
    val port = args[0].toInt()
    val pin = args[1].chunked(2).map { it.toInt(16).toByte() }.toByteArray()
    val pairingCode = args[2].chunked(2).map { it.toInt(16).toByte() }.toByteArray()
    val expectedFrames = args[3].toInt()
    val modes = listOf(VideoMode(1920, 1080, 30), VideoMode(1280, 720, 30))
    var lastFormat = local.extdisplay.transport.StreamFormat(0u, modes[0], 0u, byteArrayOf(), byteArrayOf())
    PinnedTls.connect("127.0.0.1", port, pin).use { tls ->
        val session = ReceiverSession(tls.inputStream, tls.outputStream)
        val format = session.begin(pairingCode = true, credential = pairingCode, modes = modes,
            saveCredential = { saved ->
                check(saved.size == 16 && saved.any { it != 0.toByte() }) { "Server returned an empty pairing credential" }
            }, configureDecoder = { configured -> lastFormat = configured })
        check(format.id == 1u && format.mode in modes && format.sps.isNotEmpty() && format.pps.isNotEmpty())
        var frames = 0
        var idrs = 0
        var bytes = 0
        var parameterSets = 0
        var lastTimestampUs = 0uL
        var heartbeats = 0
        val digest = MessageDigest.getInstance("SHA-256")
        while (frames < expectedFrames) {
            val message = session.read()
            if (message.header.type == MessageType.HEARTBEAT) {
                heartbeats++
                continue
            }
            check(message.header.type == MessageType.VIDEO_FRAME) { "Unexpected message ${message.header.type}" }
            if (message.header.flags == 1) {
                idrs++
                check(message.payload.copyOfRange(4, 8).contentEquals(byteArrayOf(0, 0, 0, 1)))
                if (message.payload.count { it == 0x67.toByte() } > 0) parameterSets++
            }
            check(message.header.timestampUs >= lastTimestampUs) { "Video timestamps went backwards" }
            lastTimestampUs = message.header.timestampUs
            digest.update(message.payload)
            bytes += message.payload.size
            frames++
        }
        val digestHex = digest.digest().joinToString("") { "%02x".format(it) }
        println("PASS live server: $frames frames, $idrs IDRs, $heartbeats heartbeats, $bytes payload bytes, mode ${format.mode.width}x${format.mode.height}@${format.mode.fps}, sha256=$digestHex")
    }
}
