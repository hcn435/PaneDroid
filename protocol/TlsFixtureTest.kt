package local.extdisplay.protocol

import java.io.File
import javax.net.ssl.SSLException
import local.extdisplay.transport.PinnedTls
import local.extdisplay.transport.ReceiverSession
import local.extdisplay.transport.VideoMode

fun main(args: Array<String>) {
    check(args.size == 3)
    val port = args[0].toInt()
    val pin = args[1].chunked(2).map { it.toInt(16).toByte() }.toByteArray()
    val frames = File(args[2]).readLines().filter { it.isNotEmpty() && !it.startsWith('#') }
        .map { it.split('\t') }.filter { it[1] == "valid" }
        .associate { line ->
            val bytes = line[2].split(' ').map { it.toInt(16).toByte() }.toByteArray()
            line[0] to checkNotNull(Wire.readMessage(bytes.inputStream()))
        }
    try {
        PinnedTls.connect("127.0.0.1", port, pin.copyOf().also { it[0] = (it[0].toInt() xor 1).toByte() }).use {
            error("Unexpected TLS certificate was accepted")
        }
    } catch (_: SSLException) {
        println("PASS incorrect leaf SHA-256 pin rejected")
    }
    PinnedTls.connect("127.0.0.1", port, pin).use { tls ->
        val session = ReceiverSession(tls.inputStream, tls.outputStream)
        val expectedMode = VideoMode(1920, 1080, 30)
        var configured = false
        var saved = false
        val format = session.begin(true, frames.getValue("hello").payload.copyOfRange(3, 19), listOf(expectedMode),
            saveCredential = {
                check(configured)
                check(it.contentEquals(frames.getValue("hello_ack").payload.copyOfRange(2, 18)))
                saved = true
            }, configureDecoder = {
                check(it.mode == expectedMode && it.id == 1u && it.sps[0] == 0x67.toByte() && it.pps[0] == 0x68.toByte())
                configured = true
            })
        check(saved && format.bitrate == 10_000_000u)
        val idr = session.read()
        check(idr.header.type == MessageType.VIDEO_FRAME && idr.header.flags == 1)
        println("PASS ${tls.session.protocol}: HELLO, ACK, FORMAT_READY and IDR exchanged on loopback")
    }
}
