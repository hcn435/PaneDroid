package local.extdisplay.protocol

import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

const val HEADER_BYTES = 16
const val MAX_VIDEO_BYTES = 4 * 1024 * 1024

enum class MessageType(val code: Int, val minLength: Int, val maxLength: Int) {
    HELLO(0x01, 27, 69),
    HELLO_ACK(0x02, 38, 2084),
    VIDEO_FRAME(0x10, 9, 4 + MAX_VIDEO_BYTES),
    HEARTBEAT(0x20, 0, 0),
    REQUEST_KEYFRAME(0x21, 4, 4),
    SET_FORMAT(0x22, 20, 2066),
    FORMAT_READY(0x23, 4, 4),
}

class WireException(message: String) : IOException(message)

data class Header(val type: MessageType, val flags: Int, val length: Int, val timestampUs: ULong)
data class Message(val header: Header, val payload: ByteArray)

object Wire {
    fun decodeHeader(bytes: ByteArray): Header {
        ensure(bytes.size == HEADER_BYTES, "Invalid header size")
        ensure(bytes[0].unsigned() == 0xed && bytes[1].unsigned() == 0xda, "Invalid magic bytes")
        val type = MessageType.entries.firstOrNull { it.code == bytes[2].unsigned() }
            ?: throw WireException("Unknown message type")
        val buffer = little(bytes)
        return Header(type, bytes[3].unsigned(), buffer.getInt(4), buffer.getLong(8).toULong())
            .also(::validateHeader)
    }

    fun encodeHeader(header: Header): ByteArray {
        validateHeader(header)
        return little(ByteArray(HEADER_BYTES))
            .put(0xed.toByte()).put(0xda.toByte())
            .put(header.type.code.toByte()).put(header.flags.toByte())
            .putInt(header.length).putLong(header.timestampUs.toLong()).array()
    }

    fun readMessage(input: InputStream): Message? {
        val first = input.read()
        if (first < 0) return null
        val bytes = ByteArray(HEADER_BYTES)
        bytes[0] = first.toByte()
        readExact(input, bytes, 1)
        val header = decodeHeader(bytes)
        val payload = ByteArray(header.length)
        readExact(input, payload, 0)
        return Message(header, payload).also(::validatePayload)
    }

    fun writeMessage(output: OutputStream, message: Message) {
        validatePayload(message)
        output.write(encodeHeader(message.header))
        output.write(message.payload)
    }

    fun validatePayload(message: Message) {
        validateHeader(message.header)
        val bytes = message.payload
        ensure(bytes.size == message.header.length, "Payload size does not match header")
        val data = little(bytes)
        when (message.header.type) {
            MessageType.HELLO -> {
                ensure(data.u16(0) == 1, "Unsupported version")
                ensure(bytes[2].unsigned() in 1..2, "Unknown authentication kind")
                ensure(bytes[19].unsigned() in 41..42, "Invalid maximum AVC level")
                val modes = bytes[20].unsigned()
                ensure(modes in 1..8 && bytes.size == 21 + 6 * modes, "Invalid mode count")
                repeat(modes) { validateMode(data, 21 + it * 6) }
            }
            MessageType.HELLO_ACK -> {
                ensure(data.u16(0) == 1, "Unsupported version")
                validateFormat(data, 18)
            }
            MessageType.SET_FORMAT -> validateFormat(data, 0)
            MessageType.VIDEO_FRAME -> {
                ensure(data.getInt(0) != 0, "Invalid format ID")
                ensure(data.getInt(4) == 0x0100_0000, "Missing Annex B start code")
            }
            MessageType.REQUEST_KEYFRAME, MessageType.FORMAT_READY ->
                ensure(data.getInt(0) != 0, "Invalid format ID")
            MessageType.HEARTBEAT -> Unit
        }
    }

    private fun validateHeader(header: Header) {
        ensure(header.length in header.type.minLength..header.type.maxLength, "Invalid payload length")
        if (header.type == MessageType.VIDEO_FRAME) {
            ensure(header.flags in 0..1, "Unknown video flags")
        } else {
            ensure(header.flags == 0 && header.timestampUs == 0uL, "Invalid control flags or timestamp")
        }
    }

    private fun validateMode(data: ByteBuffer, offset: Int) {
        val width = data.u16(offset)
        val height = data.u16(offset + 2)
        val fps = data.u16(offset + 4)
        ensure(width in 2..1920 && width % 2 == 0 && height in 2..1080 && height % 2 == 0
            && (fps == 30 || fps == 60), "Invalid video mode")
    }

    private fun validateFormat(data: ByteBuffer, offset: Int) {
        ensure(data.getInt(offset) != 0, "Invalid format ID")
        validateMode(data, offset + 4)
        ensure(data.getInt(offset + 10) != 0, "Invalid bitrate")
        val spsLength = data.u16(offset + 14)
        val ppsLength = data.u16(offset + 16)
        ensure(spsLength in 1..1024 && ppsLength in 1..1024
            && data.capacity() == offset + 18 + spsLength + ppsLength, "Invalid SPS/PPS lengths")
        ensure((data[offset + 18].unsigned() and 0x9f) == 7
            && (data[offset + 18 + spsLength].unsigned() and 0x9f) == 8, "Invalid SPS/PPS NAL types")
    }

    private fun readExact(input: InputStream, bytes: ByteArray, start: Int) {
        var offset = start
        while (offset < bytes.size) {
            val count = input.read(bytes, offset, bytes.size - offset)
            ensure(count > 0, "Truncated message")
            offset += count
        }
    }

    private fun little(bytes: ByteArray) = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    private fun Byte.unsigned() = toInt() and 0xff
    private fun ByteBuffer.u16(offset: Int) = getShort(offset).toInt() and 0xffff

    private fun ensure(condition: Boolean, reason: String) {
        if (!condition) throw WireException(reason)
    }
}
