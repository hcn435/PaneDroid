#pragma once

#include "../protocol/wire.h"
#include "session_timing.h"

#include <cstddef>
#include <cstdint>

namespace extdisplay {
// Deadline type shared by the plain transport and its message reader.
using Deadline = std::chrono::steady_clock::time_point;
// Plain TCP transport for a trusted local network.
//
// The original transport wrapped every message in TLS with a pinned certificate, which forced the
// user to copy a 64-character fingerprint and re-pair whenever the certificate rotated. On the
// operator's own LAN that ceremony bought nothing, so the session now runs over a plain socket. It
// keeps the same shape as the previous transport so protocol, framing and timing are unchanged.
class PlainConnection {
public:
    explicit PlainConnection(std::uintptr_t socket);
    ~PlainConnection();
    PlainConnection(const PlainConnection&) = delete;
    PlainConnection& operator=(const PlainConnection&) = delete;

    // Present for interface parity with the previous transport; there is no handshake to perform.
    void handshake(Deadline deadline);
    std::size_t read(std::uint8_t* destination, std::size_t length, Deadline deadline);
    std::size_t tryRead(std::uint8_t* destination, std::size_t length);
    void pollSocket();
    void write(const std::uint8_t* source, std::size_t length, Deadline deadline);

private:
    std::uintptr_t socket_;
    bool closed_ = false;
};

// Writes one validated protocol message with header and payload on the plain stream.
void writeMessage(PlainConnection& transport, const Message& message, Deadline deadline);
} // namespace extdisplay
