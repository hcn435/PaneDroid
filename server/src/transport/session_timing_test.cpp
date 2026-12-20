#include "session_timing.h"

#include <iostream>
#include <stdexcept>

using namespace extdisplay;
using namespace std::chrono_literals;

void require(bool accepted, const char* failure) {
    if (!accepted) throw std::runtime_error(failure);
}

int main() {
    using Action = SessionTiming::Action;
    try {
        const SessionTiming::Time start{};
        SessionTiming timing(start);
        require(timing.nextDeadline() == start + 5s, "Incorrect initial HELLO deadline");
        require(timing.poll(start + 4999ms) == Action::wait, "Early HELLO timeout");
        require(timing.poll(start + 5s) == Action::handshakeTimedOut, "Missing HELLO timeout");
        timing.handshakeFinished(start + 1s);
        timing.formatSent(start + 1s);
        require(timing.poll(start + 3s) == Action::sendHeartbeat, "Missing heartbeat");
        timing.heartbeatSent(start + 3s);
        timing.received(start + 4s);
        require(timing.nextDeadline() == start + 5s, "Wrong next deadline");
        timing.heartbeatSent(start + 5s);
        require(timing.poll(start + 6s) == Action::formatTimedOut, "Heartbeat extended format deadline");
        timing.formatConfirmed();
        require(timing.poll(start + 6s) == Action::wait, "Confirmed format still timed out");
        require(timing.poll(start + 7s) == Action::sendHeartbeat, "Heartbeat did not resume after confirmation");
        require(timing.poll(start + 10s) == Action::peerTimedOut, "Lost peer not detected");
        std::cout << "PASS timing: HELLO and format deadlines, heartbeat scheduling, 6-second peer timeout\n";
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
