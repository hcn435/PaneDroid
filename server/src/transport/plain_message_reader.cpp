#include "plain_message_reader.h"

#include <stdexcept>

namespace extdisplay {
Message PlainMessageReader::read(Deadline deadline) {
    WireHeader wireHeader{};
    if (headerFilled_ > 0) {
        std::copy(header_.begin(), header_.begin() + headerFilled_, wireHeader.begin());
    }
    std::size_t filled = headerFilled_;
    while (filled < wireHeader.size()) {
        const auto count = transport_.read(wireHeader.data() + filled, wireHeader.size() - filled, deadline);
        if (!count) throw std::runtime_error("Peer closed before the message header completed");
        filled += count;
    }
    headerFilled_ = 0;
    const auto header = decodeHeader(wireHeader);
    Message message{header, std::vector<std::uint8_t>(header.length)};
    filled = 0;
    while (filled < message.payload.size()) {
        const auto count = transport_.read(message.payload.data() + filled, message.payload.size() - filled, deadline);
        if (!count) throw std::runtime_error("Peer closed before the message payload completed");
        filled += count;
    }
    validatePayload(message);
    return message;
}

std::optional<Message> PlainMessageReader::tryRead() {
    // Complete any header left over from a previous call before starting a new message.
    if (!partial_ && headerFilled_ < header_.size()) {
        const auto count = transport_.tryRead(header_.data() + headerFilled_, header_.size() - headerFilled_);
        if (count == 0) return std::nullopt;
        headerFilled_ += count;
        if (headerFilled_ < header_.size()) return std::nullopt;
    }
    if (!partial_) {
        const auto header = decodeHeader(header_);
        partial_ = Message{header, std::vector<std::uint8_t>(header.length)};
        partialFilled_ = false;
        headerFilled_ = 0;
    }
    auto& payload = partial_->payload;
    if (payload.empty()) {
        auto message = std::move(*partial_);
        partial_.reset();
        validatePayload(message);
        return message;
    }
    std::size_t filled = 0;
    while (filled < payload.size()) {
        const auto count = transport_.tryRead(payload.data() + filled, payload.size() - filled);
        if (count == 0) return std::nullopt;
        filled += count;
    }
    partialFilled_ = true;
    auto message = std::move(*partial_);
    partial_.reset();
    validatePayload(message);
    return message;
}
} // namespace extdisplay
