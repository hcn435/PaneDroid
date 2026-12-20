#pragma once

#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <vector>

namespace extdisplay {
constexpr std::size_t headerBytes = 16;
constexpr std::uint32_t maxVideoBytes = 4 * 1024 * 1024;

enum class MessageType : std::uint8_t {
    hello = 0x01,
    helloAck = 0x02,
    videoFrame = 0x10,
    heartbeat = 0x20,
    requestKeyframe = 0x21,
    setFormat = 0x22,
    formatReady = 0x23,
};

struct WireError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Header {
    MessageType type;
    std::uint8_t flags;
    std::uint32_t length;
    std::uint64_t timestampUs;
};

struct Message {
    Header header;
    std::vector<std::uint8_t> payload;
};

using WireHeader = std::array<std::uint8_t, headerBytes>;
Header decodeHeader(const WireHeader& bytes);
WireHeader encodeHeader(const Header& header);
void validatePayload(const Message& message);
std::optional<Message> readMessage(std::istream& input);
void writeMessage(std::ostream& output, const Message& message);
} // namespace extdisplay
