#pragma once

#include <cstddef>
#include <cstdint>

namespace extdisplay {
// Convert an 8-bit SDR BGRA texture to packed, limited-range BT.709 NV12.
// The source may be larger than the destination; the image is scaled bilinearly when dimensions differ.
void bgraToNv12(const std::uint8_t* source, std::size_t sourceBytes, std::size_t sourceStride,
    unsigned sourceWidth, unsigned sourceHeight,
    unsigned width, unsigned height, std::uint8_t* destination, std::size_t destinationBytes);
} // namespace extdisplay
