#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace extdisplay {
struct AvcAccessUnit {
    std::vector<std::uint8_t> annexB;
    bool idr = false;
};

// Select the framing explicitly, since a length field can resemble a start code.
AvcAccessUnit normalizeAvc(const std::uint8_t* data, std::size_t size, unsigned lengthBytes = 0);
std::vector<std::uint8_t> avcParameterSet(const AvcAccessUnit& unit, std::uint8_t type);
} // namespace extdisplay
