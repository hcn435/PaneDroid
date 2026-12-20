#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace extdisplay {
using Credential = std::array<std::uint8_t, 16>;

struct Authorization {
    std::optional<Credential> credentialForHelloAck;
    bool needsCommit;
};

class Pairing {
public:
    using Clock = std::chrono::steady_clock;
    Pairing(Credential code, Credential pending, Clock::time_point expires,
        std::optional<Credential> saved = std::nullopt);
    std::optional<Authorization> authorize(std::uint8_t kind, const Credential& supplied, Clock::time_point now);
    std::optional<Credential> commit(const Authorization& authorization, Clock::time_point now);

private:
    Credential code_;
    Credential pending_;
    Clock::time_point expires_;
    std::optional<Credential> saved_;
    Clock::time_point retryAfter_ = Clock::time_point::min();
};
} // namespace extdisplay
