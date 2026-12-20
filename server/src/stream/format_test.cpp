#include "format.h"

#include <iostream>
#include <stdexcept>

namespace {
void check(bool accepted, const char* failure) {
    if (!accepted) throw std::runtime_error(failure);
}

template<class Operation>
bool rejected(Operation operation) {
    try { operation(); } catch (const std::invalid_argument&) { return true; } catch (const extdisplay::WireError&) { return true; }
    return false;
}
} // namespace

int main() {
    using namespace extdisplay;
    try {
        // HELLO offering 1080p30, 720p30 and 1080p60.
        Message hello{{MessageType::hello, 0, 0, 0}, {1, 0, 2}};
        hello.payload.insert(hello.payload.end(), 16, 7);
        hello.payload.push_back(41);
        hello.payload.push_back(3);
        for (const auto& mode : {std::array<std::uint16_t, 3>{1920, 1080, 30}, {1280, 720, 30}, {1920, 1080, 60}}) {
            hello.payload.push_back(static_cast<std::uint8_t>(mode[0]));
            hello.payload.push_back(static_cast<std::uint8_t>(mode[0] >> 8));
            hello.payload.push_back(static_cast<std::uint8_t>(mode[1]));
            hello.payload.push_back(static_cast<std::uint8_t>(mode[1] >> 8));
            hello.payload.push_back(static_cast<std::uint8_t>(mode[2]));
            hello.payload.push_back(static_cast<std::uint8_t>(mode[2] >> 8));
        }
        hello.header.length = static_cast<std::uint32_t>(hello.payload.size());
        validatePayload(hello);
        const auto at1080 = selectMode(hello, 1920, 1080, false);
        check(at1080.width == 1920 && at1080.height == 1080 && at1080.fps == 30, "Expected 1080p30 for a 1080p display");
        const auto at720 = selectMode(hello, 1280, 720, false);
        check(at720.width == 1280 && at720.height == 720 && at720.fps == 30, "Expected 720p30 for a 720p display");
        const auto with60 = selectMode(hello, 1920, 1080, true);
        check(with60.fps == 60, "Expected 60 fps only when explicitly enabled");
        const Mode fullRate{1920, 1080, 60};
        const Mode smooth{1280, 720, 60};
        check(negotiateMode(hello, fullRate).fps == 30, "1080p60 accepted from a Level 4.1 client");
        hello.payload[19] = 42;
        check(negotiateMode(hello, fullRate).fps == 60, "1080p60 rejected from a Level 4.2 client");
        check(negotiateMode(hello, smooth).width == 1920, "Unadvertised 720p60 did not fall back to 1080p30");
        hello.payload[20] = 4;
        hello.payload.insert(hello.payload.end(), {0x00, 0x05, 0xd0, 0x02, 60, 0});
        hello.header.length = static_cast<std::uint32_t>(hello.payload.size());
        hello.payload[19] = 41;
        const auto at720p60 = negotiateMode(hello, smooth);
        check(at720p60.width == 1280 && at720p60.height == 720 && at720p60.fps == 60,
            "The explicitly requested 720p60 mode was not selected");
        check(negotiateMode(hello, defaultMode).fps == 30, "Default mode enabled 60 fps without a request");
        check(rejected([&] { selectMode(hello, 1600, 1200, false); }), "4:3 display accepted a 16:9 mode");

        StreamFormat format{1, at1080, 10'000'000, {0x67, 0x42, 0, 0x28}, {0x68, 0x22}};
        const auto setFormat = formatMessage(MessageType::setFormat, format);
        check(setFormat.header.type == MessageType::setFormat && setFormat.header.length == 24, "Wrong SET_FORMAT size");
        const auto decoded = decodeFormat(setFormat, 0);
        check(decoded.id == 1 && decoded.mode.width == 1920 && decoded.mode.height == 1080 && decoded.mode.fps == 30
            && decoded.bitrate == 10'000'000 && decoded.sps == format.sps && decoded.pps == format.pps,
            "Format round trip changed the content");
        Message ack{{MessageType::helloAck, 0, 0, 0}, {1, 0}};
        ack.payload.insert(ack.payload.end(), 16, 0);
        ack.payload.insert(ack.payload.end(), setFormat.payload.begin(), setFormat.payload.end());
        ack.header.length = static_cast<std::uint32_t>(ack.payload.size());
        validatePayload(ack);
        check(decodeFormat(ack, 18).id == 1, "HELLO_ACK format offset is wrong");
        check(rejected([&] { decodeFormat(ack, 0); }), "HELLO_ACK format accepted at the wrong offset");

        StreamFormat invalid = format;
        invalid.id = 0;
        check(rejected([&] { formatMessage(MessageType::setFormat, invalid); }), "Zero format id accepted");
        invalid = format;
        invalid.sps.clear();
        check(rejected([&] { formatMessage(MessageType::setFormat, invalid); }), "Missing SPS accepted");
        check(rejected([&] { formatMessage(MessageType::helloAck, format); }), "Wrong message type accepted");

        const AvcAccessUnit idr{{0, 0, 0, 1, 0x65, 0x11}, true};
        const AvcAccessUnit dependent{{0, 0, 0, 1, 0x41, 0x22}, false};
        const auto idrMessage = videoMessage(format, idr, 123456);
        check(idrMessage.header.flags == 1 && idrMessage.header.timestampUs == 123456, "IDR flag or timestamp lost");
        const auto dependentMessage = videoMessage(format, dependent, 0);
        check(dependentMessage.header.flags == 0, "Dependent frame marked as IDR");
        check(rejected([&] { videoMessage(format, AvcAccessUnit{{0, 0, 0, 1}, false}, 0); }), "Short access unit accepted");
        std::cout << "PASS stream format: mode selection, format round trip, invalid formats, video framing\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
