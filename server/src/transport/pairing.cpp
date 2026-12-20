#include "pairing.h"

namespace extdisplay {
namespace {
bool matches(const Credential& lhs, const Credential& rhs) {
    // Examine the complete fixed-width credential without early exit.
    unsigned int different = 0;
    for (std::size_t index = 0; index < lhs.size(); ++index) {
        different |= lhs[index] ^ rhs[index];
    }
    return different == 0;
}
} // namespace

Pairing::Pairing(Credential code, Credential pending, Clock::time_point expires,
        std::optional<Credential> saved)
    : code_(code), pending_(pending), expires_(expires), saved_(saved) {}

std::optional<Authorization> Pairing::authorize(std::uint8_t kind, const Credential& supplied,
        Clock::time_point now) {
    if (now < retryAfter_) return std::nullopt;
    if (saved_) {
        if (kind == 2 && matches(supplied, *saved_)) return Authorization{std::nullopt, false};
    } else if (now < expires_) {
        if (kind == 1 && matches(supplied, code_)) return Authorization{pending_, true};
        if (kind == 2 && matches(supplied, pending_)) return Authorization{std::nullopt, true};
    }
    retryAfter_ = now + std::chrono::seconds(1);
    return std::nullopt;
}

std::optional<Credential> Pairing::commit(const Authorization& authorization, Clock::time_point now) {
    if (!authorization.needsCommit || saved_ || now >= expires_) return std::nullopt;
    saved_ = pending_;
    code_.fill(0);
    pending_.fill(0);
    return saved_;
}
} // namespace extdisplay
