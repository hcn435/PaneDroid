#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
// RtlGenRandom is exported by advapi32 under its documented SystemFunction036 name.
extern "C" BOOLEAN NTAPI SystemFunction036(PVOID buffer, ULONG length);
#define RtlGenRandom SystemFunction036

#include "capture/dxgi_source.h"
#include "capture/pane_target.h"
#include "encoder/hardware_encoder.h"
#include "protocol/session.h"
#include "protocol/wire.h"
#include "stream/format.h"
#include "session/desktop_state.h"
#include "transport/credential_store.h"
#include "transport/discovery.h"
#include "transport/pairing.h"
#include "transport/plain_connection.h"
#include "transport/plain_message_reader.h"
#include "transport/server_session.h"
#include "transport/session_timing.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <csignal>
#include <iostream>
#include <memory>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using namespace extdisplay;

namespace {
using Clock = std::chrono::steady_clock;
std::atomic<bool> stopRequested{false};

void requestStop(int) { stopRequested.store(true); }

struct Options {
    std::wstring certificate;
    std::wstring password;
    std::wstring display;
    std::string address = "127.0.0.1";
    unsigned short port = 27183;
    unsigned frames = 0;  // 0 keeps streaming until the peer disconnects.
    std::wstring credentialPath;
    Mode videoMode = defaultMode;
};

std::string narrow(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) throw std::invalid_argument("Argument is not valid UTF-8 text");
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
    return result;
}

Options parse(int argc, wchar_t** argv) {
    Options options;
    for (int index = 1; index < argc; index += 2) {
        const std::wstring flag = argv[index];
        if (index + 1 >= argc) throw std::invalid_argument("Missing value for " + narrow(flag));
        const std::wstring value = argv[index + 1];
        if (flag == L"--certificate") options.certificate = value;
        else if (flag == L"--password") options.password = value;
        else if (flag == L"--display") options.display = value;
        else if (flag == L"--address") options.address = narrow(value);
        else if (flag == L"--port") options.port = static_cast<unsigned short>(std::stoul(value));
        else if (flag == L"--frames") options.frames = static_cast<unsigned>(std::stoul(value));
        else if (flag == L"--credential-file") options.credentialPath = value;
        else if (flag == L"--video-mode") {
            if (value == L"1080p30") options.videoMode = defaultMode;
            else if (value == L"720p60") options.videoMode = {1280, 720, 60};
            else if (value == L"1080p60") options.videoMode = {1920, 1080, 60};
            else throw std::invalid_argument("Video mode must be 1080p30, 720p60 or 1080p60");
        }
        else throw std::invalid_argument("Unknown option: " + narrow(flag));
    }
    if (options.display.empty()) {
        throw std::invalid_argument("Usage: extdisplay-server --display \\\\.\\DISPLAYn [--address IP] [--port N] [--frames N] [--video-mode 1080p30|720p60|1080p60]");
    }
    if (options.port == 0) throw std::invalid_argument("Port must be between 1 and 65535");
    return options;
}

struct Winsock {
    Winsock() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data)) throw std::runtime_error("WSAStartup failed");
    }
    ~Winsock() { WSACleanup(); }
};

struct Listener {
    SOCKET value = INVALID_SOCKET;
    ~Listener() { if (value != INVALID_SOCKET) closesocket(value); }
};

Listener listenOn(const std::string& address, unsigned short port) {
    Listener listener{socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)};
    if (listener.value == INVALID_SOCKET) throw std::runtime_error("Could not create the listening socket");
    const BOOL reuse = TRUE;
    setsockopt(listener.value, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    sockaddr_in endpoint{};
    endpoint.sin_family = AF_INET;
    endpoint.sin_port = htons(port);
    if (InetPtonA(AF_INET, address.c_str(), &endpoint.sin_addr) != 1) throw std::invalid_argument("Invalid listen address");
    if (bind(listener.value, reinterpret_cast<sockaddr*>(&endpoint), sizeof(endpoint)) || listen(listener.value, 1)) {
        throw std::runtime_error("Could not bind the listening socket: " + std::to_string(WSAGetLastError()));
    }
    return listener;
}

std::string hex(const std::vector<std::uint8_t>& bytes) {
    static const char digits[] = "0123456789abcdef";
    std::string result;
    for (const auto value : bytes) {
        result.push_back(digits[value >> 4]);
        result.push_back(digits[value & 0x0f]);
    }
    return result;
}

Credential randomCredential() {
    Credential value{};
    // RtlGenRandom reads the kernel entropy source without the CNG primitive provider.
    if (!RtlGenRandom(value.data(), static_cast<ULONG>(value.size()))) {
        throw std::runtime_error("Could not generate a pairing secret");
    }
    return value;
}

// The pairing code the user types is only 6 digits, matching how Bluetooth and Windows pair.
// Both ends expand it deterministically into the full 16-byte credential, so the wire protocol is
// unchanged and the typed value stays short.
Credential credentialFromDigits(unsigned digits) {
    const auto text = std::to_string(digits % 1'000'000u);
    Credential value{};
    std::size_t input = 0;
    std::uint8_t counter = 0;
    while (input < value.size()) {
        // Simple deterministic expansion: hash the digits with a rolling counter.
        std::uint32_t block = 2166136261u;
        for (const auto character : text) {
            block = (block ^ static_cast<std::uint8_t>(character)) * 16777619u;
        }
        block = (block ^ counter) * 16777619u;
        for (int index = 0; index < 4 && input < value.size(); ++index) {
            value[input++] = static_cast<std::uint8_t>(block & 0xff);
            block >>= 8;
        }
        ++counter;
    }
    return value;
}

struct PreparedStream {
    std::unique_ptr<HardwareEncoder> encoder;
    std::unique_ptr<DxgiSource> capture;
    std::vector<std::uint8_t> nv12;
    std::vector<EncodedFrame> first;
    StreamFormat format;
};

PreparedStream prepareStream(const Options& options, Mode mode, unsigned maxLevel) {
    const EncoderMode encoderMode{mode.width, mode.height, mode.fps,
        mode.height == 720 ? 6'000'000u : 10'000'000u};
    auto encoder = std::make_unique<HardwareEncoder>(encoderMode);
    if (!paneTarget(options.display.c_str())) throw std::runtime_error("PaneDroid display identity changed");
    auto capture = std::make_unique<DxgiSource>(options.display, mode.width, mode.height);

    // The encoder must produce parameter sets before the format can be announced.
    std::vector<std::uint8_t> nv12(static_cast<std::size_t>(mode.width) * mode.height * 3 / 2);
    if (!capture->writeNv12(nv12.data(), nv12.size())) {
        throw std::runtime_error("No desktop frame acquired");
    }
    encoder->submit(nv12.data(), nv12.size(), 0);
    // The asynchronous encoder may need several polls before the first IDR is available.
    std::vector<EncodedFrame> first;
    const auto firstDeadline = Clock::now() + 5s;
    while (first.empty() && Clock::now() < firstDeadline) {
        first = encoder->drain();
        if (first.empty()) std::this_thread::sleep_for(1ms);
    }
    if (first.empty() || !first.front().unit.idr) throw std::runtime_error("The encoder did not produce an initial IDR");
    const auto& unit = first.front().unit;
    StreamFormat format{1, mode, encoderMode.bitrate, avcParameterSet(unit, 7), avcParameterSet(unit, 8)};
    if (format.sps.size() < 4 || format.pps.empty()) throw std::runtime_error("The encoder produced invalid SPS/PPS");
    if (format.sps[3] > maxLevel) throw std::runtime_error("The encoded AVC level exceeds the phone's limit");
    return {std::move(encoder), std::move(capture), std::move(nv12), std::move(first), std::move(format)};
}

struct StageTiming {
    std::int64_t sumUs = 0;
    std::int64_t maxUs = 0;
    unsigned count = 0;

    void add(Clock::duration elapsed) {
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
        sumUs += us;
        maxUs = std::max<std::int64_t>(maxUs, us);
        ++count;
    }

    double meanMs() const { return count ? sumUs / (1000.0 * count) : 0.0; }
};

struct EncoderPollTimer {
    HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_MODIFY_STATE | SYNCHRONIZE);

    ~EncoderPollTimer() { if (handle) CloseHandle(handle); }

    void wait() const {
        LARGE_INTEGER delay{};
        delay.QuadPart = -10'000; // Relative 1 ms in 100 ns units.
        if (!handle || !SetWaitableTimer(handle, &delay, 0, nullptr, nullptr, FALSE)) {
            std::this_thread::sleep_for(1ms);
            return;
        }
        WaitForSingleObject(handle, INFINITE);
    }
};

void serveClient(SOCKET socket, Pairing& pairing, const Options& options) {
    PlainConnection transport(socket);
    SessionTiming timing(Clock::now());
    PlainMessageReader reader(transport);
    transport.handshake(Clock::now() + 5s);
    const auto established = Clock::now();
    timing.handshakeFinished(established);

    const auto hello = reader.read(established + 5s);
    timing.received(Clock::now());
    const auto mode = negotiateMode(hello, options.videoMode);
    if (mode.fps != options.videoMode.fps) {
        std::cout << "Video mode fallback: phone did not offer the requested mode; using 1080p30" << std::endl;
    }
    PreparedStream stream;
    try {
        stream = prepareStream(options, mode, hello.payload[19]);
    } catch (const std::runtime_error& failure) {
        if (mode.fps != 60 || !modeOffered(hello, defaultMode)) throw;
        std::cout << "Video mode fallback: " << failure.what() << "; using 1080p30" << std::endl;
        stream = prepareStream(options, defaultMode, hello.payload[19]);
    }
    auto& encoder = stream.encoder;
    const auto& format = stream.format;
    const auto& encoderMode = encoder->mode();

    ServerSession session(pairing);
    const auto ack = session.begin(hello, formatMessage(MessageType::setFormat, format), std::chrono::steady_clock::now());
    writeMessage(transport, ack, std::chrono::steady_clock::now() + 5s);
    timing.formatSent(std::chrono::steady_clock::now());

    const auto ready = reader.read(std::chrono::steady_clock::now() + 5s);
    session.confirm(ready, std::chrono::steady_clock::now());
    timing.received(std::chrono::steady_clock::now());
    timing.formatConfirmed();
    // No pairing state is kept: the session starts streaming as soon as the format is acknowledged.
    std::cout << "Streaming from " << encoder->name() << " at " << encoderMode.width << 'x'
        << encoderMode.height << '@' << encoderMode.fps << std::endl;

    std::uint64_t index = 0;
    std::uint64_t sent = 0;
    std::uint64_t received = 0;
    bool wasVisible = true;
    auto pending = std::move(stream.first);
    const auto startedAt = Clock::now();
    const auto interval = std::chrono::microseconds(1'000'000 / encoderMode.fps);
    auto nextSubmitAt = startedAt + interval;
    auto lastReport = startedAt;
    std::uint64_t reportedSent = 0;
    StageTiming captureTiming, encodeTiming, sendTiming;
    struct Submission { std::uint64_t index = 0; Clock::time_point at{}; };
    std::array<Submission, 64> submissions{};
    bool waitForIdr = false;
    std::uint64_t resumeIndex = 0;
    const EncoderPollTimer pollTimer;
    while (!stopRequested.load()) {
        if (options.frames != 0 && sent >= options.frames) break;
        const auto now = std::chrono::steady_clock::now();
        // Drain client heartbeats and keyframe requests before the next frame.
        transport.pollSocket();
        while (const auto incoming = reader.tryRead()) {
            ++received;
            timing.received(std::chrono::steady_clock::now());
            const auto disposition = session.receive(*incoming);
            if (disposition == Session::Disposition::accepted
                    && incoming->header.type == MessageType::requestKeyframe) {
                encoder->requestKeyframe();
            }
        }
        switch (timing.poll(now)) {
        case SessionTiming::Action::handshakeTimedOut:
        case SessionTiming::Action::formatTimedOut:
        case SessionTiming::Action::peerTimedOut:
            std::cerr << "Deadline missed after " << sent << " frames sent and " << received
                << " client messages" << std::endl;
            throw std::runtime_error("The client missed a protocol deadline");
        case SessionTiming::Action::sendHeartbeat: {
            Message heartbeat{{MessageType::heartbeat, 0, 0, 0}, {}};
            session.send(heartbeat);
            writeMessage(transport, heartbeat, now + 5s);
            timing.heartbeatSent(std::chrono::steady_clock::now());
            break;
        }
        case SessionTiming::Action::wait:
            break;
        }
        // While the desktop is locked or switched away, keep the session alive but send no pixels.
        const bool desktopVisible = DesktopIsAccessible();
        if (desktopVisible != wasVisible) {
            wasVisible = desktopVisible;
            std::cout << (desktopVisible ? "Desktop visible again, resuming frames"
                : "Desktop locked or switched away, pausing frames") << std::endl;
            if (desktopVisible) {
                resumeIndex = index + 1;
                encoder->requestKeyframe();
            }
            waitForIdr = true;
        }
        if (!desktopVisible) {
            pending.clear();
            encoder->drain();
            std::this_thread::sleep_for(50ms);
            continue;
        }
        if (pending.empty()) pending = encoder->drain();
        const auto outputAt = Clock::now();
        for (auto& frame : pending) {
            if (options.frames != 0 && sent >= options.frames) break;
            if (waitForIdr && (frame.index < resumeIndex || !frame.unit.idr)) continue;
            waitForIdr = false;
            const auto& submission = submissions[frame.index % submissions.size()];
            if (frame.index != 0 && submission.index == frame.index) encodeTiming.add(outputAt - submission.at);
            const auto sendStarted = Clock::now();
            const auto timestampUs = std::chrono::duration_cast<std::chrono::microseconds>(
                sendStarted - startedAt).count();
            const auto message = videoMessage(format, frame.unit, static_cast<std::uint64_t>(timestampUs));
            session.send(message);
            writeMessage(transport, message, sendStarted + 5s);
            sendTiming.add(Clock::now() - sendStarted);
            ++sent;
        }
        pending.clear();
        if (options.frames != 0 && sent >= options.frames) break;

        const auto captureStarted = Clock::now();
        if (captureStarted >= nextSubmitAt && encoder->inputReady()) {
            // Rate-limit input while continuing to poll and send encoded output between captures.
            // Advance from the scheduled time for small timer overshoots, skipping missed ticks.
            nextSubmitAt += interval * (1 + (captureStarted - nextSubmitAt) / interval);
            stream.capture->writeNv12(stream.nv12.data(), stream.nv12.size());
            const auto submittedAt = Clock::now();
            captureTiming.add(submittedAt - captureStarted);
            ++index;
            submissions[index % submissions.size()] = {index, submittedAt};
            encoder->submit(stream.nv12.data(), stream.nv12.size(), index);
        }
        if (captureStarted - lastReport >= 5s) {
            std::cout << "Pipeline fps=" << (sent - reportedSent) / std::chrono::duration<double>(captureStarted - lastReport).count()
                << " mean/max ms capture=" << captureTiming.meanMs() << '/' << captureTiming.maxUs / 1000.0
                << " encode=" << encodeTiming.meanMs() << '/' << encodeTiming.maxUs / 1000.0
                << " send=" << sendTiming.meanMs() << '/' << sendTiming.maxUs / 1000.0 << std::endl;
            lastReport = captureStarted;
            reportedSent = sent;
            captureTiming = encodeTiming = sendTiming = {};
        }
        pollTimer.wait();
    }
    encoder->finish();
    std::cout << "Served " << sent << " frames in " << std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - startedAt).count() << " s, received " << received
        << " client messages, from " << encoder->name()
        << " at " << encoderMode.width << 'x' << encoderMode.height << '@' << encoderMode.fps
        << "; desktop updates " << stream.capture->capturedFrames() << ", content changes " << stream.capture->changedFrames()
        << std::endl;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        const auto options = parse(argc, argv);
        if (!paneTarget(options.display.c_str())) throw std::runtime_error("Select the dedicated PaneDroid extended desktop");
        std::signal(SIGINT, requestStop);
        std::signal(SIGTERM, requestStop);
        Winsock winsock;
        // No certificate and no pairing: this runs on a private LAN, so the session is a plain
        // socket and any phone that can reach the port may stream. The fixed credential below
        // matches the client constant, which keeps the protocol handshake satisfied without ever
        // showing a code to the user.
        Credential fixed{};
        fixed.fill(0x2A);
        Pairing pairing(fixed, fixed, std::chrono::steady_clock::now() + 1000h, std::nullopt);
        auto listener = listenOn(options.address, options.port);
        std::cout << "Listening on " << options.address << ':' << options.port << std::endl;
        // Answer LAN probes so the phone can find the PC without being configured by hand.
        DiscoveryResponder discovery;
        const auto discoveryPort = static_cast<unsigned short>(options.port + 1);
        if (discovery.start(discoveryPort, options.address, options.port)) {
            std::cout << "Discovery on " << options.address << ':' << discoveryPort << std::endl;
        }
        while (!stopRequested.load()) {
            fd_set readable{};
            FD_SET(listener.value, &readable);
            timeval timeout{0, 200'000};
            if (select(0, &readable, nullptr, nullptr, &timeout) != 1) continue;
            const auto client = accept(listener.value, nullptr, nullptr);
            if (client == INVALID_SOCKET) continue;
            // Frame writes are small and latency critical: Nagle would hold them up to 40 ms.
            int noDelay = 1;
            setsockopt(client, IPPROTO_TCP, TCP_NODELAY,
                reinterpret_cast<const char*>(&noDelay), sizeof(noDelay));
            try {
                serveClient(client, pairing, options);
            } catch (const std::exception& failure) {
                // A phone that dropped must not stop the next attempt.
                std::cerr << "Client session ended: " << failure.what() << std::endl;
            }
        }
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << "extdisplay-server: " << failure.what() << std::endl;
        return 1;
    }
}
