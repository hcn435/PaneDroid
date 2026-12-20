#include "session.h"
#include "../transport/server_session.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace {
class FragmentedInput : public std::stringbuf {
public:
    explicit FragmentedInput(const std::string& bytes) : std::stringbuf(bytes) {}
protected:
    std::streamsize xsgetn(char* data, std::streamsize size) override {
        return std::stringbuf::xsgetn(data, std::min<std::streamsize>(size, 3));
    }
};

void check(bool condition, const std::string& label) {
    if (!condition) throw std::runtime_error(label);
}

bool rejected(const std::string& bytes) {
    std::istringstream input(bytes);
    try {
        extdisplay::readMessage(input);
        return false;
    } catch (const extdisplay::WireError&) {
        return true;
    }
}
void checkSession(const std::unordered_map<std::string, extdisplay::Message>& frames) {
    using extdisplay::Peer;
    extdisplay::Session session;
    const auto accept = [&](Peer sender, const char* name) { session.accept(sender, frames.at(name)); };
    const auto reject = [&](Peer sender, const extdisplay::Message& frame) {
        try { session.accept(sender, frame); } catch (const extdisplay::WireError&) { return; }
        throw std::runtime_error("Unexpected frame accepted by session");
    };
    auto ready1 = frames.at("format_ready");
    ready1.payload[0] = 1;
    auto dependent1 = frames.at("video_idr");
    dependent1.header.flags = 0;
    auto idr2 = frames.at("video_idr");
    idr2.payload[0] = 2;
    reject(Peer::phone, frames.at("heartbeat"));
    reject(Peer::pc, frames.at("hello"));
    accept(Peer::phone, "hello");
    accept(Peer::pc, "hello_ack");
    accept(Peer::phone, "heartbeat");
    reject(Peer::pc, frames.at("video_idr"));
    reject(Peer::phone, frames.at("format_ready"));
    session.accept(Peer::phone, ready1);
    reject(Peer::pc, dependent1);
    accept(Peer::pc, "video_idr");
    accept(Peer::phone, "request_keyframe");
    session.accept(Peer::pc, dependent1);
    accept(Peer::pc, "set_format");
    check(session.accept(Peer::phone, frames.at("request_keyframe")) == extdisplay::Session::Disposition::ignored,
        "Late request from old format was not ignored");
    reject(Peer::pc, idr2);
    accept(Peer::phone, "format_ready");
    reject(Peer::pc, frames.at("video_idr"));
    session.accept(Peer::pc, idr2);
    check(session.currentFormat() == 2 && session.maySendDependentFrames(), "Second format not streaming");
}
void checkAuthentication(const std::unordered_map<std::string, extdisplay::Message>& frames) {
    using namespace extdisplay;
    using namespace std::chrono_literals;
    const Pairing::Clock::time_point now{};
    const Credential code{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    const Credential token{16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    Pairing pairing(code, token, now + 5min);
    auto format = frames.at("set_format");
    format.payload[0] = 1;
    const auto hello = frames.at("hello");
    auto ready = frames.at("format_ready");
    ready.payload[0] = 1;
    const auto reject = [](auto operation) {
        try { operation(); } catch (const WireError&) { return; }
        throw std::runtime_error("Invalid server session action succeeded");
    };
    ServerSession first(pairing);
    reject([&] { first.begin(hello, format, now); });
    std::copy_n(hello.payload.begin() + 21, 6, format.payload.begin() + 4);
    const auto ack = first.begin(hello, format, now);
    check(ack.header.type == MessageType::helloAck && std::equal(token.begin(), token.end(), ack.payload.begin() + 2),
        "Initial ACK did not return the pending credential");
    check(first.receive(frames.at("heartbeat")) == Session::Disposition::accepted, "Pending session rejected heartbeat");
    reject([&] { first.send(frames.at("video_idr")); });
    auto resumeHello = hello;
    resumeHello.payload[2] = 2;
    std::copy(token.begin(), token.end(), resumeHello.payload.begin() + 3);
    ServerSession resumed(pairing);
    auto resumeAck = resumed.begin(resumeHello, format, now + 1s);
    check(std::all_of(resumeAck.payload.begin() + 2, resumeAck.payload.begin() + 18,
        [](std::uint8_t value) { return value == 0; }), "Reconnect sent a new credential");
    check(resumed.confirm(ready, now + 1s) == token, "Reconnect did not commit pending credential");
    resumed.send(frames.at("video_idr"));
    ServerSession next(pairing);
    reject([&] { next.begin(hello, format, now + 2s); });
    next.begin(resumeHello, format, now + 3s);
    check(!next.confirm(ready, now + 3s), "Saved credential should not be persisted again");
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        std::ifstream fixture(argv[1]);
        check(static_cast<bool>(fixture), "Open fixture file");
        std::string line;
        std::string coalesced;
        std::unordered_map<std::string, extdisplay::Message> frames;
        std::size_t valid = 0;
        std::size_t invalid = 0;
        while (std::getline(fixture, line)) {
            if (line.empty() || line.front() == '#') continue;
            std::istringstream fields(line);
            std::string name, kind, hex;
            std::getline(fields, name, '\t');
            std::getline(fields, kind, '\t');
            std::string bytes;
            while (fields >> hex) bytes.push_back(static_cast<char>(std::stoul(hex, nullptr, 16)));
            if (kind == "valid") {
                FragmentedInput fragments(bytes);
                std::istream input(&fragments);
                const auto message = extdisplay::readMessage(input);
                check(message.has_value() && !extdisplay::readMessage(input), name + " framing");
                std::ostringstream output;
                extdisplay::writeMessage(output, *message);
                check(output.str() == bytes, name + " round trip");
                coalesced += bytes;
                frames.emplace(name, *message);
                if (name == "hello") {
                    auto unknownVersion = bytes;
                    unknownVersion[16] = 2;
                    check(rejected(unknownVersion), "Unsupported hello version accepted");
                }
                if (name == "set_format") {
                    auto badSps = bytes;
                    badSps[34] = 0x65;
                    check(rejected(badSps), "Wrong SPS NAL type accepted");
                }
                ++valid;
            } else {
                check(rejected(bytes), name + " was accepted");
                ++invalid;
            }
        }
        std::istringstream input(coalesced);
        std::size_t messages = 0;
        while (extdisplay::readMessage(input)) ++messages;
        check(messages == valid && valid == 7 && invalid == 13, "Fixture coverage");
        checkSession(frames);
        checkAuthentication(frames);
        std::cout << "PASS server session: offered modes, pending pairing, confirmed streaming and credential reconnect\n";
        std::cout << "PASS C++: " << valid << " round trips, " << invalid
                  << " invalid frames, fragmented and coalesced reads, two payload rejection checks\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
