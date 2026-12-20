#pragma once

#include <chrono>
#include <optional>

namespace extdisplay {

// All times are local monotonic values. The caller feeds only validated messages.
class SessionTiming {
public:
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;
    enum class Action { wait, sendHeartbeat, handshakeTimedOut, formatTimedOut, peerTimedOut };

    explicit SessionTiming(Time tlsEstablished) : handshakeDeadline_(tlsEstablished + handshakeLimit) {}

    void handshakeFinished(Time now) {
        handshakeDeadline_.reset();
        heartbeatDue_ = now + heartbeatInterval;
        peerDue_ = now + peerLimit;
    }

    void received(Time now) {
        if (peerDue_) peerDue_ = now + peerLimit;
    }

    void heartbeatSent(Time now) {
        if (heartbeatDue_) heartbeatDue_ = now + heartbeatInterval;
    }

    void formatSent(Time now) { formatDue_ = now + handshakeLimit; }
    void formatConfirmed() { formatDue_.reset(); }

    Action poll(Time now) const {
        if (expired(handshakeDeadline_, now)) return Action::handshakeTimedOut;
        if (expired(formatDue_, now)) return Action::formatTimedOut;
        if (expired(peerDue_, now)) return Action::peerTimedOut;
        if (expired(heartbeatDue_, now)) return Action::sendHeartbeat;
        return Action::wait;
    }

    std::optional<Time> nextDeadline() const {
        std::optional<Time> earliest;
        for (const auto deadline : {handshakeDeadline_, formatDue_, peerDue_, heartbeatDue_}) {
            if (deadline && (!earliest || *deadline < *earliest)) earliest = deadline;
        }
        return earliest;
    }

private:
    static bool expired(const std::optional<Time>& deadline, Time now) {
        return deadline && now >= *deadline;
    }

    static constexpr auto handshakeLimit = std::chrono::seconds(5);
    static constexpr auto heartbeatInterval = std::chrono::seconds(2);
    static constexpr auto peerLimit = std::chrono::seconds(6);
    std::optional<Time> handshakeDeadline_;
    std::optional<Time> formatDue_;
    std::optional<Time> peerDue_;
    std::optional<Time> heartbeatDue_;
};
} // namespace extdisplay
