#pragma once

#include "pairing.h"
#include "../protocol/session.h"

namespace extdisplay {
// Authentication and stream ordering are independent of the encrypted socket backend.
// The caller sends outputs in order and persists the credential returned by confirmation.
class ServerSession {
public:
    explicit ServerSession(Pairing& pairing) : pairing_(pairing) {}

    Message begin(const Message& hello, const Message& initialFormat, Pairing::Clock::time_point now);
    std::optional<Credential> confirm(const Message& ready, Pairing::Clock::time_point now);
    void send(const Message& message);
    Session::Disposition receive(const Message& message);

private:
    Pairing& pairing_;
    Session session_;
    std::optional<Authorization> authorization_;
    bool authenticated_ = false;
};
} // namespace extdisplay
