#include "avc.h"

#include <stdexcept>

namespace extdisplay {
namespace {
constexpr std::uint8_t startCode[] = {0, 0, 0, 1};
constexpr std::size_t maxAccessUnit = 4U * 1024 * 1024;

struct Start {
    std::size_t begin;
    std::size_t payload;
};

Start findStart(const std::uint8_t* data, std::size_t size, std::size_t from) {
    unsigned zeroes = 0;
    for (auto index = from; index < size; ++index) {
        if (data[index] == 1 && zeroes >= 2) {
            return {index - zeroes, index + 1};
        }
        if (data[index] == 0) ++zeroes;
        else zeroes = 0;
    }
    return {size, size};
}

void appendNal(AvcAccessUnit& unit, const std::uint8_t* begin, std::size_t length) {
    if (length == 0 || (begin[0] & 0x80) || (begin[0] & 0x1f) == 0) {
        throw std::invalid_argument("Invalid AVC NAL unit");
    }
    if (unit.annexB.size() + sizeof(startCode) + length > maxAccessUnit) {
        throw std::invalid_argument("AVC access unit exceeds maximum");
    }
    unit.idr |= (begin[0] & 0x1f) == 5;
    unit.annexB.insert(unit.annexB.end(), std::begin(startCode), std::end(startCode));
    unit.annexB.insert(unit.annexB.end(), begin, begin + length);
}
} // namespace

AvcAccessUnit normalizeAvc(const std::uint8_t* data, std::size_t size, unsigned lengthBytes) {
    if (!data || size == 0 || size > maxAccessUnit || lengthBytes > 4) {
        throw std::invalid_argument("Invalid AVC sample size or length width");
    }
    AvcAccessUnit unit;
    unit.annexB.reserve(size);
    if (lengthBytes == 0) {
        auto start = findStart(data, size, 0);
        if (start.begin != 0) throw std::invalid_argument("Missing AVC start code");
        for (;;) {
            const auto next = findStart(data, size, start.payload);
            appendNal(unit, data + start.payload, next.begin - start.payload);
            if (next.begin == size) break;
            start = next;
        }
    } else {
        std::size_t position = 0;
        while (position < size) {
            if (size - position < lengthBytes) throw std::invalid_argument("Short AVC NAL length");
            std::size_t length = 0;
            for (unsigned index = 0; index < lengthBytes; ++index) {
                length = (length << 8) | data[position++];
            }
            if (size - position < length) throw std::invalid_argument("Short AVC NAL payload");
            appendNal(unit, data + position, length);
            position += length;
        }
    }
    return unit;
}

std::vector<std::uint8_t> avcParameterSet(const AvcAccessUnit& unit, std::uint8_t type) {
    const auto* data = unit.annexB.data();
    const auto size = unit.annexB.size();
    for (auto start = findStart(data, size, 0); start.payload < size;) {
        const auto next = findStart(data, size, start.payload);
        if ((data[start.payload] & 0x1f) == type) {
            return {data + start.payload, data + next.begin};
        }
        start = next;
    }
    return {};
}
} // namespace extdisplay
