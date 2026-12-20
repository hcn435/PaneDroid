#include "format.h"

#include <algorithm>
#include <stdexcept>

namespace extdisplay {
namespace {
void put16(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

std::uint32_t get16(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    return bytes[offset] | (static_cast<std::uint32_t>(bytes[offset + 1]) << 8);
}

std::uint32_t get32(const std::vector<std::uint8_t>& bytes, std::size_t offset) {
    std::uint32_t value = 0;
    for (int index = 0; index < 4; ++index) value |= static_cast<std::uint32_t>(bytes[offset + index]) << (8 * index);
    return value;
}

bool fitsDisplay(const Mode& mode, unsigned displayWidth, unsigned displayHeight) {
    if (mode.width > displayWidth || mode.height > displayHeight) return false;
    // Keep the display aspect ratio within one percent so text is not distorted.
    const auto displayRatio = displayWidth * 1000ull / displayHeight;
    const auto modeRatio = mode.width * 1000ull / mode.height;
    const auto difference = displayRatio > modeRatio ? displayRatio - modeRatio : modeRatio - displayRatio;
    return difference * 100 <= displayRatio;
}
} // namespace

Message formatMessage(MessageType type, const StreamFormat& format) {
    if (type != MessageType::setFormat) throw std::invalid_argument("Format messages use the SET_FORMAT type");
    if (format.id == 0 || format.sps.empty() || format.pps.empty() || format.sps.size() > 1024 || format.pps.size() > 1024
            || format.bitrate == 0) {
        throw std::invalid_argument("Invalid stream format");
    }
    std::vector<std::uint8_t> payload;
    payload.reserve(18 + format.sps.size() + format.pps.size());
    put32(payload, format.id);
    put16(payload, format.mode.width);
    put16(payload, format.mode.height);
    put16(payload, format.mode.fps);
    put32(payload, format.bitrate);
    put16(payload, static_cast<std::uint32_t>(format.sps.size()));
    put16(payload, static_cast<std::uint32_t>(format.pps.size()));
    payload.insert(payload.end(), format.sps.begin(), format.sps.end());
    payload.insert(payload.end(), format.pps.begin(), format.pps.end());
    Message message{{type, 0, static_cast<std::uint32_t>(payload.size()), 0}, std::move(payload)};
    validatePayload(message);
    return message;
}

StreamFormat decodeFormat(const Message& message, std::size_t offset) {
    if ((message.header.type != MessageType::setFormat || offset != 0)
            && (message.header.type != MessageType::helloAck || offset != 18)) {
        throw WireError("Message does not carry a format at the requested offset");
    }
    validatePayload(message);
    const auto& bytes = message.payload;
    StreamFormat format;
    format.id = get32(bytes, offset);
    format.mode.width = get16(bytes, offset + 4);
    format.mode.height = get16(bytes, offset + 6);
    format.mode.fps = get16(bytes, offset + 8);
    format.bitrate = get32(bytes, offset + 10);
    const auto spsLength = get16(bytes, offset + 14);
    const auto ppsLength = get16(bytes, offset + 16);
    format.sps.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset + 18),
        bytes.begin() + static_cast<std::ptrdiff_t>(offset + 18 + spsLength));
    format.pps.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset + 18 + spsLength),
        bytes.begin() + static_cast<std::ptrdiff_t>(offset + 18 + spsLength + ppsLength));
    return format;
}

Mode selectMode(const Message& hello, unsigned displayWidth, unsigned displayHeight, bool allow60fps) {
    if (hello.header.type != MessageType::hello) throw WireError("Expected HELLO to select a mode");
    validatePayload(hello);
    const auto count = hello.payload[20];
    std::optional<Mode> best;
    for (std::size_t index = 0; index < count; ++index) {
        const auto offset = 21 + index * 6;
        const Mode candidate{get16(hello.payload, offset), get16(hello.payload, offset + 2), get16(hello.payload, offset + 4)};
        if ((candidate.fps == 60 && !allow60fps) || !fitsDisplay(candidate, displayWidth, displayHeight)) continue;
        const auto pixels = static_cast<std::uint64_t>(candidate.width) * candidate.height;
        const auto bestPixels = best ? static_cast<std::uint64_t>(best->width) * best->height : 0;
        // Prefer the largest area, then the higher frame rate when it was explicitly enabled.
        const bool betterFps = allow60fps ? candidate.fps > best->fps : candidate.fps < best->fps;
        if (!best || pixels > bestPixels || (pixels == bestPixels && betterFps)) best = candidate;
    }
    if (!best) throw WireError("The phone offers no mode that fits the virtual display");
    return *best;
}

bool modeOffered(const Message& hello, const Mode& mode) {
    if (hello.header.type != MessageType::hello) throw WireError("Expected HELLO to check offered modes");
    validatePayload(hello);
    const auto count = hello.payload[20];
    for (std::size_t index = 0; index < count; ++index) {
        const auto offset = 21 + index * 6;
        if (get16(hello.payload, offset) == mode.width && get16(hello.payload, offset + 2) == mode.height
                && get16(hello.payload, offset + 4) == mode.fps) {
            return true;
        }
    }
    return false;
}

Mode negotiateMode(const Message& hello, const Mode& requested) {
    if (modeOffered(hello, requested) &&
            (requested.fps != 60 || requested.height < 1080 || hello.payload[19] >= 42)) {
        return requested;
    }
    if (modeOffered(hello, defaultMode)) return defaultMode;
    throw WireError("The phone offers neither the requested mode nor 1080p30");
}

Message videoMessage(const StreamFormat& format, const AvcAccessUnit& unit, std::uint64_t timestampUs) {
    if (format.id == 0 || unit.annexB.size() < 5 || unit.annexB.size() > maxVideoBytes) {
        throw std::invalid_argument("Invalid video frame");
    }
    std::vector<std::uint8_t> payload;
    payload.reserve(4 + unit.annexB.size());
    put32(payload, format.id);
    payload.insert(payload.end(), unit.annexB.begin(), unit.annexB.end());
    Message message{{MessageType::videoFrame, static_cast<std::uint8_t>(unit.idr ? 1 : 0),
        static_cast<std::uint32_t>(payload.size()), timestampUs}, std::move(payload)};
    validatePayload(message);
    return message;
}
} // namespace extdisplay
