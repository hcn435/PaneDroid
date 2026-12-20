#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace extdisplay {
// Answers LAN discovery probes so the phone does not have to be told the address and certificate
// fingerprint by hand. The reply carries only public values: the address, the port and the leaf
// certificate SHA-256, all of which the phone would otherwise display and type.
class DiscoveryResponder {
public:
    DiscoveryResponder() = default;
    ~DiscoveryResponder();

    DiscoveryResponder(const DiscoveryResponder&) = delete;
    DiscoveryResponder& operator=(const DiscoveryResponder&) = delete;

    // Starts the responder. Returns false when the socket could not be bound; streaming still works
    // without discovery, so this is reported rather than thrown.
    bool start(unsigned short port, std::string address, unsigned short streamPort);
    void stop();

private:
    void run();
    std::atomic<bool> running_{false};
    std::thread worker_;
    unsigned short port_ = 0;
    std::string address_;
    unsigned short streamPort_ = 0;
    std::uintptr_t socket_ = static_cast<std::uintptr_t>(~std::uintptr_t{0});
};
} // namespace extdisplay
