package local.extdisplay.transport

import local.extdisplay.protocol.Header
import local.extdisplay.protocol.Message
import local.extdisplay.protocol.MessageType
import local.extdisplay.protocol.Peer
import local.extdisplay.protocol.Session
import local.extdisplay.protocol.Wire
import local.extdisplay.protocol.WireException
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

data class VideoMode(val width: Int, val height: Int, val fps: Int)

data class StreamFormat(
    val id: UInt,
    val mode: VideoMode,
    val bitrate: UInt,
    val sps: ByteArray,
    val pps: ByteArray,
)

class ReceiverSession(private val input: InputStream, private val output: OutputStream) {
    private val order = Session()

    fun begin(
        pairingCode: Boolean,
        credential: ByteArray,
        modes: List<VideoMode>,
        maxLevel: Int = 41,
        saveCredential: (ByteArray) -> Unit,
        configureDecoder: (StreamFormat) -> Unit,
    ): StreamFormat {
        require(credential.size == 16 && modes.size in 1..8 && maxLevel in 41..42)
        require(modes.all { it.width in 2..1920 && it.height in 2..1080 && it.width % 2 == 0 &&
            it.height % 2 == 0 && (it.fps == 30 || it.fps == 60) })
        val payload = ByteBuffer.allocate(21 + modes.size * 6).order(ByteOrder.LITTLE_ENDIAN)
        payload.putShort(1).put(if (pairingCode) 1 else 2).put(credential).put(maxLevel.toByte()).put(modes.size.toByte())
        for (mode in modes) {
            payload.putShort(mode.width.toShort()).putShort(mode.height.toShort()).putShort(mode.fps.toShort())
        }
        send(MessageType.HELLO, payload.array())
        val ack = read()
        if (ack.header.type != MessageType.HELLO_ACK) throw WireException("Expected initial HELLO_ACK")
        val format = decodeFormat(ack, 18)
        if (format.mode !in modes) throw WireException("Server chose a mode not offered by this client")
        val saved = ack.payload.copyOfRange(2, 18)
        if (pairingCode == saved.all { it == 0.toByte() }) throw WireException("Invalid HELLO_ACK credential")
        configureDecoder(format)
        if (pairingCode) saveCredential(saved)
        sendReady(format.id)
        return format
    }

    fun read(): Message {
        val message = Wire.readMessage(input) ?: throw WireException("Server closed the stream")
        order.accept(Peer.PC, message)
        return message
    }

    fun sendReady(id: UInt) = send(MessageType.FORMAT_READY, formatPayload(id))
    fun requestKeyframe(id: UInt) = send(MessageType.REQUEST_KEYFRAME, formatPayload(id))
    fun heartbeat() = send(MessageType.HEARTBEAT, byteArrayOf())

    private fun send(type: MessageType, payload: ByteArray) {
        val message = Message(Header(type, 0, payload.size, 0uL), payload)
        order.accept(Peer.PHONE, message)
        Wire.writeMessage(output, message)
        output.flush()
    }

    private fun formatPayload(id: UInt) = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN)
        .putInt(id.toInt()).array()

    companion object {
        fun decodeFormat(message: Message, offset: Int = 0): StreamFormat {
            if ((message.header.type != MessageType.SET_FORMAT || offset != 0) &&
                (message.header.type != MessageType.HELLO_ACK || offset != 18)) {
                throw WireException("Message does not contain a format at the requested offset")
            }
            Wire.validatePayload(message)
            val data = ByteBuffer.wrap(message.payload).order(ByteOrder.LITTLE_ENDIAN)
            data.position(offset)
            val id = data.int.toUInt()
            val mode = VideoMode(data.short.toInt() and 0xffff, data.short.toInt() and 0xffff, data.short.toInt() and 0xffff)
            val bitrate = data.int.toUInt()
            val spsLength = data.short.toInt() and 0xffff
            val ppsLength = data.short.toInt() and 0xffff
            val sps = ByteArray(spsLength).also { data.get(it) }
            val pps = ByteArray(ppsLength).also { data.get(it) }
            return StreamFormat(id, mode, bitrate, sps, pps)
        }
    }
}
