#include "wire.h"

namespace extdisplay {
namespace {
template<class Integer>
Integer readLittle(const std::uint8_t* bytes) {
    std::uint64_t result = 0;
    for (std::size_t index = 0; index < sizeof(Integer); ++index) {
        result |= static_cast<std::uint64_t>(bytes[index]) << (8 * index);
    }
    return static_cast<Integer>(result);
}

template<class Integer>
void writeLittle(std::uint8_t* bytes, Integer value) {
    for (std::size_t index = 0; index < sizeof(Integer); ++index) {
        bytes[index] = static_cast<std::uint8_t>(value >> (8 * index));
    }
}

void require(bool valid, const char* reason) {
    if (!valid) {
        throw WireError(reason);
    }
}

void validateHeader(const Header& header) {
    std::uint32_t minLength = 0;
    std::uint32_t maxLength = 0;
    switch (header.type) {
    case MessageType::hello: minLength = 27; maxLength = 69; break;
    case MessageType::helloAck: minLength = 38; maxLength = 2084; break;
    case MessageType::videoFrame: minLength = 9; maxLength = 4 + maxVideoBytes; break;
    case MessageType::heartbeat: break;
    case MessageType::requestKeyframe:
    case MessageType::formatReady: minLength = maxLength = 4; break;
    case MessageType::setFormat: minLength = 20; maxLength = 2066; break;
    default: throw WireError("Unknown message type");
    }
    require(header.length >= minLength && header.length <= maxLength, "Invalid payload length");
    if (header.type == MessageType::videoFrame) {
        require(header.flags <= 1, "Unknown video flags");
    } else {
        require(header.flags == 0 && header.timestampUs == 0, "Invalid control flags or timestamp");
    }
}

void validateMode(const std::uint8_t* mode) {
    const auto width = readLittle<std::uint16_t>(mode);
    const auto height = readLittle<std::uint16_t>(mode + 2);
    const auto fps = readLittle<std::uint16_t>(mode + 4);
    require(width > 0 && width <= 1920 && width % 2 == 0 && height > 0 && height <= 1080
        && height % 2 == 0 && (fps == 30 || fps == 60), "Invalid video mode");
}

void validateFormat(const std::uint8_t* format, std::size_t size) {
    require(readLittle<std::uint32_t>(format) != 0, "Invalid format ID");
    validateMode(format + 4);
    require(readLittle<std::uint32_t>(format + 10) != 0, "Invalid bitrate");
    const auto spsLength = readLittle<std::uint16_t>(format + 14);
    const auto ppsLength = readLittle<std::uint16_t>(format + 16);
    require(spsLength > 0 && spsLength <= 1024 && ppsLength > 0 && ppsLength <= 1024
        && size == 18U + spsLength + ppsLength, "Invalid SPS/PPS lengths");
    require((format[18] & 0x9f) == 7 && (format[18 + spsLength] & 0x9f) == 8, "Invalid SPS/PPS NAL types");
}

void readExact(std::istream& input, std::uint8_t* data, std::size_t size) {
    while (size != 0) {
        const auto received = input.rdbuf()->sgetn(reinterpret_cast<char*>(data), static_cast<std::streamsize>(size));
        require(received > 0, "Truncated message");
        const auto count = static_cast<std::size_t>(received);
        data += count;
        size -= count;
    }
}
} // namespace

Header decodeHeader(const WireHeader& bytes) {
    require(bytes[0] == 0xed && bytes[1] == 0xda, "Invalid magic bytes");
    Header header{static_cast<MessageType>(bytes[2]), bytes[3], readLittle<std::uint32_t>(&bytes[4]),
        readLittle<std::uint64_t>(&bytes[8])};
    validateHeader(header);
    return header;
}

WireHeader encodeHeader(const Header& header) {
    validateHeader(header);
    WireHeader bytes{0xed, 0xda, static_cast<std::uint8_t>(header.type), header.flags};
    writeLittle(&bytes[4], header.length);
    writeLittle(&bytes[8], header.timestampUs);
    return bytes;
}

void validatePayload(const Message& message) {
    validateHeader(message.header);
    require(message.payload.size() == message.header.length, "Payload size does not match header");
    const auto* data = message.payload.data();
    const auto size = message.payload.size();
    switch (message.header.type) {
    case MessageType::hello: {
        require(readLittle<std::uint16_t>(data) == 1, "Unsupported version");
        require(data[2] == 1 || data[2] == 2, "Unknown authentication kind");
        require(data[19] == 41 || data[19] == 42, "Invalid maximum AVC level");
        const auto modes = data[20];
        require(modes >= 1 && modes <= 8 && size == 21U + 6U * modes, "Invalid mode count");
        for (std::size_t index = 0; index < modes; ++index) {
            validateMode(data + 21 + index * 6);
        }
        break;
    }
    case MessageType::helloAck:
        require(readLittle<std::uint16_t>(data) == 1, "Unsupported version");
        validateFormat(data + 18, size - 18);
        break;
    case MessageType::setFormat:
        validateFormat(data, size);
        break;
    case MessageType::videoFrame:
        require(data[4] == 0 && data[5] == 0 && data[6] == 0 && data[7] == 1, "Missing Annex B start code");
        [[fallthrough]];
    case MessageType::requestKeyframe:
    case MessageType::formatReady:
        require(readLittle<std::uint32_t>(data) != 0, "Invalid format ID");
        break;
    case MessageType::heartbeat:
        break;
    }
}

std::optional<Message> readMessage(std::istream& input) {
    const auto first = input.get();
    if (first == std::istream::traits_type::eof()) {
        require(input.eof() && !input.bad(), "Reading message failed");
        return std::nullopt;
    }
    WireHeader bytes{};
    bytes[0] = static_cast<std::uint8_t>(first);
    readExact(input, bytes.data() + 1, bytes.size() - 1);
    Header header = decodeHeader(bytes);
    Message message{header, std::vector<std::uint8_t>(header.length)};
    readExact(input, message.payload.data(), message.payload.size());
    validatePayload(message);
    return message;
}

void writeMessage(std::ostream& output, const Message& message) {
    validatePayload(message);
    const auto bytes = encodeHeader(message.header);
    output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (!message.payload.empty()) {
        output.write(reinterpret_cast<const char*>(message.payload.data()), message.payload.size());
    }
    require(static_cast<bool>(output), "Writing message failed");
}
} // namespace extdisplay
