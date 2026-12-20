package local.extdisplay.protocol

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import local.extdisplay.transport.ReconnectBackoff

private class FragmentedInput(bytes: ByteArray) : ByteArrayInputStream(bytes) {
    override fun read(bytes: ByteArray, offset: Int, length: Int): Int =
        super.read(bytes, offset, minOf(length, 3))
}

private fun rejected(bytes: ByteArray): Boolean = try {
    Wire.readMessage(ByteArrayInputStream(bytes))
    false
} catch (_: WireException) {
    true
}

private fun checkSession(frames: Map<String, Message>) {
    val session = Session()
    fun accept(sender: Peer, name: String) = session.accept(sender, frames.getValue(name))
    fun reject(sender: Peer, frame: Message) {
        try {
            session.accept(sender, frame)
            error("Unexpected frame accepted by session")
        } catch (_: WireException) {
            return
        }
    }
    val ready = frames.getValue("format_ready")
    val idr = frames.getValue("video_idr")
    val ready1 = ready.copy(payload = ready.payload.copyOf().also { it[0] = 1 })
    val dependent1 = idr.copy(header = idr.header.copy(flags = 0))
    val idr2 = idr.copy(payload = idr.payload.copyOf().also { it[0] = 2 })
    reject(Peer.PHONE, frames.getValue("heartbeat"))
    reject(Peer.PC, frames.getValue("hello"))
    accept(Peer.PHONE, "hello")
    accept(Peer.PC, "hello_ack")
    accept(Peer.PHONE, "heartbeat")
    reject(Peer.PC, idr)
    reject(Peer.PHONE, ready)
    session.accept(Peer.PHONE, ready1)
    reject(Peer.PC, dependent1)
    session.accept(Peer.PC, idr)
    accept(Peer.PHONE, "request_keyframe")
    session.accept(Peer.PC, dependent1)
    accept(Peer.PC, "set_format")
    check(session.accept(Peer.PHONE, frames.getValue("request_keyframe")) == Session.Disposition.IGNORED) {
        "Late request from old format was not ignored"
    }
    reject(Peer.PC, idr2)
    session.accept(Peer.PHONE, ready)
    reject(Peer.PC, idr)
    session.accept(Peer.PC, idr2)
    check(session.currentFormat == 2u && session.maySendDependentFrames)
}

fun main(args: Array<String>) {
    check(args.size == 1)
    var valid = 0
    var invalid = 0
    val coalesced = ByteArrayOutputStream()
    val frames = mutableMapOf<String, Message>()
    File(args[0]).useLines { rows ->
        rows.filter { it.isNotEmpty() && !it.startsWith('#') }.forEach { row ->
            val (name, kind, hex) = row.split('\t')
            val bytes = hex.split(' ').map { it.toInt(16).toByte() }.toByteArray()
            if (kind == "valid") {
                val stream = FragmentedInput(bytes)
                val message = checkNotNull(Wire.readMessage(stream)) { "$name missing" }
                check(Wire.readMessage(stream) == null) { "$name reached trailing bytes" }
                val output = ByteArrayOutputStream()
                Wire.writeMessage(output, message)
                check(output.toByteArray().contentEquals(bytes)) { "$name round trip" }
                coalesced.write(bytes)
                frames[name] = message
                if (name == "hello") {
                    check(rejected(bytes.copyOf().also { it[16] = 2 })) { "Unsupported hello version accepted" }
                }
                if (name == "set_format") {
                    check(rejected(bytes.copyOf().also { it[34] = 0x65 })) { "Wrong SPS NAL type accepted" }
                }
                valid++
            } else {
                check(rejected(bytes)) { "$name was accepted" }
                invalid++
            }
        }
    }
    val stream = ByteArrayInputStream(coalesced.toByteArray())
    var messages = 0
    while (Wire.readMessage(stream) != null) messages++
    check(messages == valid && valid == 7 && invalid == 13)
    checkSession(frames)
    val retry = ReconnectBackoff()
    check(retry.nextDelayMs(100) == 1_000L)
    check(retry.nextDelayMs(1_100) == 2_000L)
    check(retry.nextDelayMs(3_100) == 5_000L)
    check(retry.nextDelayMs(8_100) == 10_000L)
    check(retry.nextDelayMs(18_100) == 10_000L)
    check(retry.nextDelayMs(290_100) == null)
    retry.onFirstIdr()
    check(retry.nextDelayMs(310_000) == 1_000L)
    println("PASS Kotlin reconnect schedule and deadline")
    println("PASS Kotlin: $valid round trips, $invalid invalid frames, fragmented and coalesced reads, two payload rejection checks")
}
