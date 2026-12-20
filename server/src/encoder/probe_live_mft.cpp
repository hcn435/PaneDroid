#define NOMINMAX
#include <windows.h>

#include "../capture/dxgi_source.h"
#include "hardware_encoder.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

namespace {
constexpr unsigned frameCount = 90;
constexpr unsigned forcedKeyframe = 45;

struct Summary {
    unsigned samples = 0;
    unsigned idrs = 0;
    bool firstIdr = false;
    bool forcedIdrObserved = false;
    bool parameterSets = false;
};

void fillSynthetic(std::vector<std::uint8_t>& frame, const extdisplay::EncoderMode& mode, unsigned index) {
    const auto width = mode.width;
    for (unsigned row = 0; row < mode.height; ++row) {
        auto* line = frame.data() + static_cast<std::size_t>(row) * width;
        for (unsigned column = 0; column < width; ++column) {
            line[column] = ((column / 64 + row / 64 + index / 5) & 1) ? 192 : 40;
        }
    }
    std::fill_n(frame.data() + static_cast<std::size_t>(width) * mode.height,
        frame.size() - static_cast<std::size_t>(width) * mode.height, std::uint8_t{128});
}

void collect(Summary& summary, std::vector<extdisplay::EncodedFrame>& frames, std::ostream& stream) {
    for (auto& frame : frames) {
        if (summary.samples++ == 0) summary.firstIdr = frame.unit.idr;
        stream.write(reinterpret_cast<const char*>(frame.unit.annexB.data()), frame.unit.annexB.size());
        if (!stream) throw std::runtime_error("Could not write AVC sample");
        if (!frame.unit.idr) continue;
        ++summary.idrs;
        summary.forcedIdrObserved |= frame.index == forcedKeyframe;
        const auto sps = extdisplay::avcParameterSet(frame.unit, 7);
        const auto pps = extdisplay::avcParameterSet(frame.unit, 8);
        if (sps.size() >= 4 && !pps.empty()) {
            summary.parameterSets = true;
            if (sps[1] != 66 || (sps[2] & 0x40) == 0 || sps[3] > 41) {
                throw std::runtime_error("Encoder did not emit the expected AVC profile and level");
            }
        }
        std::cout << "IDR index=" << frame.index << " bytes=" << frame.unit.annexB.size() << '\n';
    }
    frames.clear();
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2 && argc != 3 && argc != 4) {
        std::wcerr << L"Usage: probe_live_mft OUTPUT.h264 [SECONDARY_DISPLAY [1280x720|1920x1080]]\n";
        return 2;
    }
    try {
        const std::wstring requested = argc == 4 ? argv[3] : L"1920x1080";
        if (requested != L"1280x720" && requested != L"1920x1080") throw std::invalid_argument("Unsupported output size");
        const extdisplay::EncoderMode mode{requested == L"1280x720" ? 1280u : 1920u,
            requested == L"1280x720" ? 720u : 1080u, 30, requested == L"1280x720" ? 5'000'000u : 10'000'000u};
        std::unique_ptr<extdisplay::DxgiSource> capture;
        if (argc >= 3) capture = std::make_unique<extdisplay::DxgiSource>(argv[2], mode.width, mode.height);
        extdisplay::HardwareEncoder encoder(mode);
        std::cout << "Hardware encoder: " << encoder.name() << '\n';
        std::ofstream stream(std::filesystem::path(argv[1]), std::ios::binary | std::ios::trunc);
        if (!stream) throw std::runtime_error("Could not open output file");

        std::vector<std::uint8_t> frame(static_cast<std::size_t>(mode.width) * mode.height * 3 / 2);
        std::vector<double> latencies;
        Summary summary;
        const auto startedAt = std::chrono::steady_clock::now();
        for (unsigned index = 0; index < frameCount; ++index) {
            // Pace the synthetic producer at the stream rate to approximate the eventual capture input.
            std::this_thread::sleep_until(startedAt + std::chrono::microseconds(index * 1'000'000LL / mode.fps));
            const auto submittedAt = std::chrono::steady_clock::now();
            if (capture) {
                capture->writeNv12(frame.data(), frame.size());
            } else {
                fillSynthetic(frame, mode, index);
            }
            if (index == forcedKeyframe) encoder.requestKeyframe();
            encoder.submit(frame.data(), frame.size(), index);
            auto ready = encoder.drain();
            latencies.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - submittedAt).count());
            collect(summary, ready, stream);
        }
        auto rest = encoder.finish();
        collect(summary, rest, stream);
        stream.close();
        if (!stream) throw std::runtime_error("Could not finalize AVC file");
        if (summary.samples != frameCount || !summary.firstIdr || !summary.forcedIdrObserved || !summary.parameterSets) {
            throw std::runtime_error("Missing output frames, requested IDR or parameter sets");
        }
        std::sort(latencies.begin(), latencies.end());
        std::cout << (capture ? "DXGI/NV12" : "Synthetic NV12") << " submit-to-drained-output latency ms: P50="
            << latencies[(latencies.size() - 1) / 2] << " P95=" << latencies[(latencies.size() * 95 + 99) / 100 - 1]
            << " MAX=" << latencies.back() << '\n';
        if (capture) {
            std::cout << "Desktop texture captures=" << capture->capturedFrames()
                      << " changed frames=" << capture->changedFrames() << '\n';
            if (capture->changedFrames() < 2) throw std::runtime_error("Desktop test did not observe a change");
        }
        std::cout << "PASS hardware AVC " << mode.width << 'x' << mode.height << '@' << mode.fps
            << " samples=" << summary.samples << " IDR=" << summary.idrs
            << " forced-IDR-observed=" << summary.forcedIdrObserved << '\n';
        return 0;
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
