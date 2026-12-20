#include "hardware_encoder.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool accepted, const char* failure) {
    if (!accepted) throw std::runtime_error(failure);
}

void fillSynthetic(std::vector<std::uint8_t>& frame, const extdisplay::EncoderMode& mode, unsigned index) {
    const auto width = mode.width;
    for (unsigned row = 0; row < mode.height; ++row) {
        auto* line = frame.data() + static_cast<std::size_t>(row) * width;
        for (unsigned column = 0; column < width; ++column) {
            line[column] = ((column / 64 + row / 64 + index / 5) & 1) ? 192 : 40;
        }
    }
    std::fill_n(frame.data() + static_cast<std::size_t>(width) * mode.height, frame.size() - static_cast<std::size_t>(width) * mode.height,
        std::uint8_t{128});
}
} // namespace

int main() {
    try {
        const extdisplay::EncoderMode mode{1920, 1080, 30, 10'000'000};
        extdisplay::HardwareEncoder encoder(mode);
        check(!encoder.name().empty(), "Hardware encoder name was not reported");
        std::cout << "Hardware encoder: " << encoder.name() << '\n';
        std::vector<std::uint8_t> frame(static_cast<std::size_t>(mode.width) * mode.height * 3 / 2);
        constexpr unsigned frameCount = 90;
        constexpr unsigned forcedIndex = 45;
        constexpr unsigned secondForcedIndex = 60;
        std::vector<extdisplay::EncodedFrame> frames;
        for (unsigned index = 0; index < frameCount; ++index) {
            fillSynthetic(frame, mode, index);
            if (index == forcedIndex || index == secondForcedIndex) encoder.requestKeyframe();
            encoder.submit(frame.data(), frame.size(), index);
            auto ready = encoder.drain();
            frames.insert(frames.end(), std::make_move_iterator(ready.begin()), std::make_move_iterator(ready.end()));
        }
        auto rest = encoder.finish();
        frames.insert(frames.end(), std::make_move_iterator(rest.begin()), std::make_move_iterator(rest.end()));
        check(frames.size() == frameCount, "Encoded frame count does not match the input count");
        unsigned idr = 0;
        bool forcedObserved = false;
        bool secondForcedObserved = false;
        bool parameterSets = false;
        for (unsigned index = 0; index < frameCount; ++index) {
            check(frames[index].index == index, "Encoded frames were reordered");
            if (!frames[index].unit.idr) continue;
            ++idr;
            forcedObserved |= index == forcedIndex;
            secondForcedObserved |= index == secondForcedIndex;
            const auto sps = extdisplay::avcParameterSet(frames[index].unit, 7);
            const auto pps = extdisplay::avcParameterSet(frames[index].unit, 8);
            if (sps.size() >= 4 && pps.size() >= 1) {
                parameterSets = true;
                check(sps[1] == 66 && (sps[2] & 0x40) != 0 && sps[3] <= 41, "Unexpected AVC profile or level");
            }
        }
        check(frames.front().unit.idr, "First encoded frame is not an IDR");
        check(idr >= 3 && forcedObserved && secondForcedObserved, "Each requested keyframe was not produced");
        check(parameterSets, "Encoded stream lacks SPS/PPS");
        try {
            encoder.submit(frame.data(), frame.size(), frameCount);
            throw std::runtime_error("Finished encoder accepted another frame");
        } catch (const std::logic_error&) {
        }
        std::vector<std::uint8_t> tooSmall(16);
        extdisplay::HardwareEncoder sizing(mode);
        try {
            sizing.submit(tooSmall.data(), tooSmall.size(), 0);
            throw std::runtime_error("Short NV12 input was accepted");
        } catch (const std::invalid_argument&) {
        }
        bool rejectedMode = false;
        try {
            extdisplay::HardwareEncoder invalid(extdisplay::EncoderMode{1921, 1080, 30, 10'000'000});
        } catch (const std::invalid_argument&) {
            rejectedMode = true;
        }
        check(rejectedMode, "Invalid encoder mode was accepted");
        std::cout << "PASS hardware encoder: " << frameCount << " ordered frames, " << idr << " IDRs, repeated requested IDRs at "
                  << forcedIndex << " and " << secondForcedIndex << ", SPS/PPS, finished and invalid-input checks\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
