package local.extdisplay.protocol

import java.nio.ByteBuffer
import java.nio.ByteOrder

enum class Peer { PHONE, PC }

// Apply to received messages and to messages the endpoint is ready to send.
class Session {
    private enum class Phase { HELLO, ACKNOWLEDGE, READY, IDR, STREAMING }

    private var phase = Phase.HELLO
    var currentFormat: UInt = 0u
        private set
    val maySendDependentFrames: Boolean get() = phase == Phase.STREAMING

    enum class Disposition { ACCEPTED, IGNORED }

    fun accept(sender: Peer, message: Message): Disposition {
        Wire.validatePayload(message)
        when (message.header.type) {
            MessageType.HELLO -> {
                requireOrder(sender == Peer.PHONE && phase == Phase.HELLO)
                phase = Phase.ACKNOWLEDGE
            }
            MessageType.HELLO_ACK -> {
                requireOrder(sender == Peer.PC && phase == Phase.ACKNOWLEDGE && message.formatId(18) == 1u)
                currentFormat = 1u
                phase = Phase.READY
            }
            MessageType.HEARTBEAT -> requireOrder(currentFormat != 0u)
            MessageType.FORMAT_READY -> {
                requireOrder(sender == Peer.PHONE && phase == Phase.READY && message.formatId() == currentFormat)
                phase = Phase.IDR
            }
            MessageType.VIDEO_FRAME -> {
                requireOrder(sender == Peer.PC && (phase == Phase.IDR || phase == Phase.STREAMING)
                    && message.formatId() == currentFormat && (phase == Phase.STREAMING || message.header.flags == 1))
                phase = Phase.STREAMING
            }
            MessageType.REQUEST_KEYFRAME -> {
                requireOrder(sender == Peer.PHONE)
                if (message.formatId() < currentFormat) return Disposition.IGNORED
                requireOrder((phase == Phase.IDR || phase == Phase.STREAMING) && message.formatId() == currentFormat)
                // A request does not invalidate dependent frames already in transit.
            }
            MessageType.SET_FORMAT -> {
                requireOrder(sender == Peer.PC && (phase == Phase.IDR || phase == Phase.STREAMING)
                    && currentFormat != UInt.MAX_VALUE && message.formatId() == currentFormat + 1u)
                currentFormat++
                phase = Phase.READY
            }
        }
        return Disposition.ACCEPTED
    }

    private fun Message.formatId(offset: Int = 0): UInt =
        ByteBuffer.wrap(payload).order(ByteOrder.LITTLE_ENDIAN).getInt(offset).toUInt()

    private fun requireOrder(accepted: Boolean) {
        if (!accepted) throw WireException("Unexpected direction, message order or format ID")
    }
}
