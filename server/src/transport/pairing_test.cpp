#include "pairing.h"

#include <iostream>
#include <stdexcept>

using namespace extdisplay;
using namespace std::chrono_literals;

void check(bool fact, const char* failure) {
    if (!fact) throw std::runtime_error(failure);
}

int main() {
    try {
        const auto start = Pairing::Clock::now();
        const Credential code{1, 2, 3};
        const Credential token{4, 5, 6};
        const Credential wrong{1, 2, 4};
        Pairing pairing(code, token, start + 5min);
        check(!pairing.authorize(1, wrong, start), "Wrong code accepted");
        check(!pairing.authorize(1, code, start + 500ms), "Retry delay not enforced");
        const auto initial = pairing.authorize(1, code, start + 1s);
        check(initial && initial->credentialForHelloAck == token && initial->needsCommit, "Wrong initial pairing state");
        const auto retry = pairing.authorize(1, code, start + 2s);
        check(retry && retry->credentialForHelloAck == token, "Retry changed uncommitted token");
        const auto reconnected = pairing.authorize(2, token, start + 3s);
        check(reconnected && !reconnected->credentialForHelloAck && reconnected->needsCommit,
            "Uncommitted token could not reconnect");
        check(pairing.commit(*reconnected, start + 3s) == token, "Pairing commit lost token");
        check(pairing.authorize(2, token, start + 6min).has_value(), "Saved token expired with code");
        check(!pairing.authorize(1, code, start + 6min), "Committed code accepted a second time");
        Pairing fresh(code, token, start + 5min);
        const auto expiring = fresh.authorize(1, code, start + 299s);
        check(expiring && !fresh.commit(*expiring, start + 5min), "Expired handshake committed");
        check(!fresh.authorize(2, token, start + 5min), "Expired pending token accepted");
        Pairing restored(code, token, start, token);
        check(restored.authorize(2, token, start).has_value(), "Restored saved token rejected");
        std::cout << "PASS C++ pairing: wrong and expired credentials, rate limiting, disconnect before commit, saved token\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
