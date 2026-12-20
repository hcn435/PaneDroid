#include "session.h"

#include <limits>

namespace extdisplay {
namespace {
std::uint32_t formatId(const Message& message, std::size_t offset = 0) {
    const auto& bytes = message.payload;
    return static_cast<std::uint32_t>(bytes[offset])
        | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8)
        | (static_cast<std::uint32_t>(bytes[offset + 2]) << 16)
        | (static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

void requireOrder(bool accepted) {
    if (!accepted) throw WireError("Unexpected direction, message order or format ID");
}
} // namespace

Session::Disposition Session::accept(Peer sender, const Message& message) {
    validatePayload(message);
    switch (message.header.type) {
    case MessageType::hello:
        requireOrder(sender == Peer::phone && phase_ == Phase::hello);
        phase_ = Phase::acknowledge;
        break;
    case MessageType::helloAck:
        requireOrder(sender == Peer::pc && phase_ == Phase::acknowledge && formatId(message, 18) == 1);
        format_ = 1;
        phase_ = Phase::ready;
        break;
    case MessageType::heartbeat:
        requireOrder(format_ != 0);
        break;
    case MessageType::formatReady:
        requireOrder(sender == Peer::phone && phase_ == Phase::ready && formatId(message) == format_);
        phase_ = Phase::idr;
        break;
    case MessageType::videoFrame:
        requireOrder(sender == Peer::pc && (phase_ == Phase::idr || phase_ == Phase::streaming)
            && formatId(message) == format_ && (phase_ == Phase::streaming || message.header.flags == 1));
        phase_ = Phase::streaming;
        break;
    case MessageType::requestKeyframe:
        requireOrder(sender == Peer::phone);
        if (formatId(message) < format_) return Disposition::ignored;
        requireOrder((phase_ == Phase::idr || phase_ == Phase::streaming) && formatId(message) == format_);
        // A request does not invalidate dependent frames already in transit.
        break;
    case MessageType::setFormat:
        requireOrder(sender == Peer::pc && (phase_ == Phase::idr || phase_ == Phase::streaming)
            && format_ != std::numeric_limits<std::uint32_t>::max() && formatId(message) == format_ + 1);
        ++format_;
        phase_ = Phase::ready;
        break;
    }
    return Disposition::accepted;
}
} // namespace extdisplay
