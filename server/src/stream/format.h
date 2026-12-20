#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../encoder/hardware_encoder.h"
#include "../protocol/wire.h"

namespace extdisplay {
struct Mode {
    unsigned width = 0;
    unsigned height = 0;
    unsigned fps = 0;
};

struct StreamFormat {
    std::uint32_t id = 0;
    Mode mode;
    std::uint32_t bitrate = 0;
    std::vector<std::uint8_t> sps;
    std::vector<std::uint8_t> pps;
};

// Builds the SET_FORMAT payload; the caller picks the generation id and mode.
Message formatMessage(MessageType type, const StreamFormat& format);
StreamFormat decodeFormat(const Message& message, std::size_t offset);

// Chooses a mode offered by the phone that the encoder can produce at the virtual display size.
Mode selectMode(const Message& hello, unsigned displayWidth, unsigned displayHeight, bool allow60fps);

// Reports whether the phone's HELLO explicitly offers this exact mode.
bool modeOffered(const Message& hello, const Mode& mode);

inline constexpr Mode defaultMode{1920, 1080, 30};
Mode negotiateMode(const Message& hello, const Mode& requested);

// Builds a VIDEO_FRAME payload for one encoded access unit.
Message videoMessage(const StreamFormat& format, const AvcAccessUnit& unit, std::uint64_t timestampUs);
} // namespace extdisplay
