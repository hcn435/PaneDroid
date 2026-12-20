#include "server_session.h"

#include <algorithm>

namespace extdisplay {
Message ServerSession::begin(const Message& hello, const Message& initialFormat, Pairing::Clock::time_point now) {
    if (hello.header.type != MessageType::hello || initialFormat.header.type != MessageType::setFormat) {
        throw WireError("Expected HELLO and initial format");
    }
    Session pending;
    pending.accept(Peer::phone, hello);
    validatePayload(initialFormat);
    if (authenticated_ || authorization_) throw WireError("Session already began");
    const auto selectedMode = initialFormat.payload.begin() + 4;
    bool supportedMode = false;
    for (auto offered = hello.payload.begin() + 21; offered != hello.payload.end(); offered += 6) {
        if (std::equal(offered, offered + 6, selectedMode)) {
            supportedMode = true;
            break;
        }
    }
    if (!supportedMode) throw WireError("Initial format is not among the offered modes");
    Credential presented{};
    std::copy_n(hello.payload.begin() + 3, presented.size(), presented.begin());
    const auto authorization = pairing_.authorize(hello.payload[2], presented, now);
    if (!authorization) throw WireError("Pairing authentication failed");
    const auto token = authorization->credentialForHelloAck.value_or(Credential{});
    Message ack{{MessageType::helloAck, 0, 0, 0}, {1, 0}};
    ack.payload.insert(ack.payload.end(), token.begin(), token.end());
    ack.payload.insert(ack.payload.end(), initialFormat.payload.begin(), initialFormat.payload.end());
    ack.header.length = static_cast<std::uint32_t>(ack.payload.size());
    pending.accept(Peer::pc, ack);
    session_ = pending;
    authorization_ = authorization;
    return ack;
}

std::optional<Credential> ServerSession::confirm(const Message& ready, Pairing::Clock::time_point now) {
    if (!authorization_ || authenticated_ || ready.header.type != MessageType::formatReady) {
        throw WireError("Expected initial FORMAT_READY");
    }
    auto pending = session_;
    pending.accept(Peer::phone, ready);
    std::optional<Credential> committed;
    if (authorization_->needsCommit) {
        committed = pairing_.commit(*authorization_, now);
        if (!committed) throw WireError("Pairing expired before confirmation");
    }
    session_ = pending;
    authorization_.reset();
    authenticated_ = true;
    return committed;
}

void ServerSession::send(const Message& message) {
    if (!authenticated_ && (!authorization_ || message.header.type != MessageType::heartbeat)) {
        throw WireError("Session has not completed pairing");
    }
    session_.accept(Peer::pc, message);
}

Session::Disposition ServerSession::receive(const Message& message) {
    if (!authenticated_ && (!authorization_ || message.header.type != MessageType::heartbeat)) {
        throw WireError("Session has not completed pairing");
    }
    return session_.accept(Peer::phone, message);
}
} // namespace extdisplay
