#pragma once

#include "avc.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace extdisplay {
struct EncoderMode {
    unsigned width = 0;
    unsigned height = 0;
    unsigned fps = 0;
    std::uint32_t bitrate = 0;
};

struct EncodedFrame {
    AvcAccessUnit unit;
    std::uint64_t index = 0;
};

// Asynchronous hardware H.264 MFT producing Annex B access units at a requested mode.
class HardwareEncoder {
public:
    explicit HardwareEncoder(EncoderMode mode);
    ~HardwareEncoder();
    HardwareEncoder(const HardwareEncoder&) = delete;
    HardwareEncoder& operator=(const HardwareEncoder&) = delete;

    const EncoderMode& mode() const;
    const std::string& name() const;
    bool inputReady();
    // The caller's buffer must hold width*height*3/2 packed NV12 bytes.
    void submit(const std::uint8_t* nv12, std::size_t bytes, std::uint64_t index);
    void requestKeyframe();
    std::vector<EncodedFrame> drain();
    // Orderly end of input; returns the remaining encoded frames.
    std::vector<EncodedFrame> finish();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace extdisplay
