#include "plain_connection.h"

#include "../protocol/wire.h"

#include <winsock2.h>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string>

namespace extdisplay {
namespace {
long long remainingMs(Deadline deadline) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now()).count();
    return left > 0 ? static_cast<long long>(left) : 0;
}
} // namespace

PlainConnection::PlainConnection(std::uintptr_t socket) : socket_(socket) {}

PlainConnection::~PlainConnection() {
    if (!closed_ && socket_ != static_cast<std::uintptr_t>(~std::uintptr_t{0})) {
        ::closesocket(static_cast<SOCKET>(socket_));
    }
}

void PlainConnection::handshake(Deadline) {
    // Nothing to negotiate: the socket is already a usable bidirectional stream.
}

std::size_t PlainConnection::read(std::uint8_t* destination, std::size_t length, Deadline deadline) {
    if (!destination || length == 0) throw std::invalid_argument("Plain read needs a buffer");
    const auto socket = static_cast<SOCKET>(socket_);
    const auto cutoff = deadline;
    std::size_t total = 0;
    while (total < length) {
        if (std::chrono::steady_clock::now() >= cutoff) {
            throw std::runtime_error("Plain socket deadline expired");
        }
        fd_set readable{};
        FD_SET(socket, &readable);
        timeval timeout{};
        const auto wait = static_cast<long>(std::min<long long>(remainingMs(cutoff), 1000));
        timeout.tv_sec = wait / 1000;
        timeout.tv_usec = (wait % 1000) * 1000;
        const auto ready = ::select(0, &readable, nullptr, nullptr, &timeout);
        if (ready == 0) continue;
        if (ready == SOCKET_ERROR) throw std::runtime_error("Plain socket select failed");
        const auto received = ::recv(socket, reinterpret_cast<char*>(destination) + total,
            static_cast<int>(length - total), 0);
        if (received == 0) throw std::runtime_error("Peer closed the connection");
        if (received == SOCKET_ERROR) throw std::runtime_error("Plain socket receive failed");
        total += static_cast<std::size_t>(received);
    }
    return total;
}

std::size_t PlainConnection::tryRead(std::uint8_t* destination, std::size_t length) {
    if (!destination || length == 0) return 0;
    const auto socket = static_cast<SOCKET>(socket_);
    fd_set readable{};
    FD_SET(socket, &readable);
    timeval timeout{0, 0};
    if (::select(0, &readable, nullptr, nullptr, &timeout) != 1) return 0;
    const auto received = ::recv(socket, reinterpret_cast<char*>(destination),
        static_cast<int>(length), 0);
    if (received == SOCKET_ERROR) throw std::runtime_error("Plain socket receive failed");
    if (received == 0) throw std::runtime_error("Peer closed the connection");
    return static_cast<std::size_t>(received);
}

void PlainConnection::pollSocket() {
    // Plain sockets have no ciphertext layer to drain; incoming bytes are already readable.
}

void PlainConnection::write(const std::uint8_t* source, std::size_t length, Deadline deadline) {
    if (!source || length == 0) return;
    const auto socket = static_cast<SOCKET>(socket_);
    std::size_t sent = 0;
    while (sent < length) {
        if (std::chrono::steady_clock::now() >= deadline) {
            throw std::runtime_error("Plain socket write deadline expired");
        }
        const auto written = ::send(socket, reinterpret_cast<const char*>(source) + sent,
            static_cast<int>(length - sent), 0);
        if (written == SOCKET_ERROR) throw std::runtime_error("Plain socket send failed");
        sent += static_cast<std::size_t>(written);
    }
}
void writeMessage(PlainConnection& transport, const Message& message, Deadline deadline) {
    validatePayload(message);
    const auto header = encodeHeader(message.header);
    transport.write(header.data(), header.size(), deadline);
    if (!message.payload.empty()) {
        transport.write(message.payload.data(), message.payload.size(), deadline);
    }
}
} // namespace extdisplay
