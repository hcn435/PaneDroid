#include "discovery.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace extdisplay {
namespace {
// A single probe packet with a fixed marker; only datagrams carrying it are answered, so unrelated
// broadcast traffic on the same port is ignored.
constexpr char probeMagic[] = "EXTDISPLAY-DISCOVER-2";
constexpr char replyMagic[] = "EXTDISPLAY-HERE-2";
} // namespace

DiscoveryResponder::~DiscoveryResponder() { stop(); }

bool DiscoveryResponder::start(unsigned short port, std::string address, unsigned short streamPort) {
    if (running_.load()) return true;
    port_ = port;
    address_ = std::move(address);
    streamPort_ = streamPort;

    const auto socketValue = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socketValue == INVALID_SOCKET) return false;
    socket_ = static_cast<std::uintptr_t>(socketValue);

    // Bind to the same interface the stream listens on so the reply is reachable from the phone.
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_port = htons(port);
    if (InetPtonA(AF_INET, address_.c_str(), &local.sin_addr) != 1) {
        local.sin_addr.s_addr = INADDR_ANY;
    }
    if (::bind(socketValue, reinterpret_cast<sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR) {
        ::closesocket(socketValue);
        socket_ = static_cast<std::uintptr_t>(~std::uintptr_t{0});
        return false;
    }

    running_.store(true);
    worker_ = std::thread(&DiscoveryResponder::run, this);
    return true;
}

void DiscoveryResponder::stop() {
    if (!running_.exchange(false)) return;
    if (socket_ != static_cast<std::uintptr_t>(~std::uintptr_t{0})) {
        // Closing the socket unblocks the pending recv.
        ::closesocket(static_cast<SOCKET>(socket_));
        socket_ = static_cast<std::uintptr_t>(~std::uintptr_t{0});
    }
    if (worker_.joinable()) worker_.join();
}

void DiscoveryResponder::run() {
    char buffer[256]{};
    while (running_.load()) {
        fd_set readable{};
        FD_SET(static_cast<SOCKET>(socket_), &readable);
        timeval timeout{0, 200'000};
        if (::select(0, &readable, nullptr, nullptr, &timeout) != 1) continue;

        sockaddr_in remote{};
        int remoteSize = sizeof(remote);
        const auto received = ::recvfrom(static_cast<SOCKET>(socket_), buffer, sizeof(buffer) - 1, 0,
            reinterpret_cast<sockaddr*>(&remote), &remoteSize);
        if (received <= 0) continue;
        buffer[received] = '\0';
        if (std::strncmp(buffer, probeMagic, sizeof(probeMagic) - 1) != 0) continue;

        // The reply carries only the address and port. There is no certificate any more, so sending
        // a fingerprint field made the phone reject every answer as malformed.
        std::string reply = replyMagic;
        reply += ' ';
        reply += address_;
        reply += ' ';
        reply += std::to_string(streamPort_);

        ::sendto(static_cast<SOCKET>(socket_), reply.data(), static_cast<int>(reply.size()), 0,
            reinterpret_cast<const sockaddr*>(&remote), remoteSize);
    }
}
} // namespace extdisplay
