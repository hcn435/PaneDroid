#pragma once

#include "wire.h"

namespace extdisplay {
enum class Peer { phone, pc };

// Each endpoint applies this to received messages and to messages it is ready to send.
class Session {
public:
    enum class Disposition { accepted, ignored };
    Disposition accept(Peer sender, const Message& message);
    std::uint32_t currentFormat() const { return format_; }
    bool maySendDependentFrames() const { return phase_ == Phase::streaming; }

private:
    enum class Phase { hello, acknowledge, ready, idr, streaming };
    Phase phase_ = Phase::hello;
    std::uint32_t format_ = 0;
};
} // namespace extdisplay
