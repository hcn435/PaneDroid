#include "avc.h"

#include <iostream>
#include <stdexcept>

namespace {
void check(bool accepted, const char* failure) {
    if (!accepted) throw std::runtime_error(failure);
}

bool rejected(const std::vector<std::uint8_t>& bytes, unsigned lengthBytes = 0) {
    try {
        extdisplay::normalizeAvc(bytes.data(), bytes.size(), lengthBytes);
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}
} // namespace

int main() {
    try {
        const std::vector<std::uint8_t> normalized{0,0,0,1,0x67,0x42,0,0,0,1,0x68,0x22,0,0,0,1,0x65,0x77};
        const std::vector<std::uint8_t> mixed{0,0,1,0x67,0x42,0,0,0,1,0x68,0x22,0,0,1,0x65,0x77};
        const std::vector<std::uint8_t> prefixed{0,2,0x67,0x42,0,2,0x68,0x22,0,2,0x65,0x77};
        const auto unit = extdisplay::normalizeAvc(mixed.data(), mixed.size());
        check(unit.idr && unit.annexB == normalized, "Mixed Annex B start codes failed");
        check(extdisplay::normalizeAvc(prefixed.data(), prefixed.size(), 2).annexB == normalized,
            "Length-prefixed sample failed");
        check(extdisplay::avcParameterSet(unit, 7) == std::vector<std::uint8_t>{0x67,0x42}, "Missing SPS");
        check(extdisplay::avcParameterSet(unit, 8) == std::vector<std::uint8_t>{0x68,0x22}, "Missing PPS");
        check(rejected({0,0,0,1}), "Empty NAL accepted");
        check(rejected({0,4,0x65}, 2), "Truncated NAL accepted");
        check(rejected({0,0,0,1,0x80}), "Forbidden NAL bit accepted");
        check(rejected({0x65,0x77}), "Missing start code accepted");
        std::cout << "PASS AVC framing, SPS/PPS, IDR and four invalid samples\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
