#pragma once

#include "../protocol/wire.h"
#include "plain_connection.h"
#include "session_timing.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace extdisplay {
// Reads length-prefixed protocol messages from a plain socket.
//
// This mirrors the previous TLS reader so the session code is unchanged: a header is read first,
// then its payload. A message that spans several reads stays buffered until complete, and tryRead
// never waits for the network.
class PlainMessageReader {
public:
    explicit PlainMessageReader(PlainConnection& transport) : transport_(transport) {}

    Message read(Deadline deadline);
    std::optional<Message> tryRead();

private:
    PlainConnection& transport_;
    // A partially received message stays here until the rest arrives.
    std::optional<Message> partial_;
    bool partialFilled_ = false;
    std::size_t headerFilled_ = 0;
    WireHeader header_{};
};
} // namespace extdisplay
