#include "bgra_nv12.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <vector>

namespace extdisplay {
namespace {
constexpr unsigned maxDimension = 16384;
constexpr std::uint64_t one = 256;

// Integer approximations of the limited-range BT.709 matrix, scaled by 256.
std::uint8_t luma(std::uint32_t blue, std::uint32_t green, std::uint32_t red) {
    return static_cast<std::uint8_t>(16 + (47 * red + 157 * green + 16 * blue + 128) / 256);
}

void chroma(std::uint32_t blue, std::uint32_t green, std::uint32_t red, std::uint8_t* result) {
    const auto b = static_cast<std::int64_t>(blue);
    const auto g = static_cast<std::int64_t>(green);
    const auto r = static_cast<std::int64_t>(red);
    const auto u = (128 * 1024 - 26 * r - 87 * g + 113 * b + 512) / 1024;
    const auto v = (128 * 1024 + 113 * r - 102 * g - 11 * b + 512) / 1024;
    result[0] = static_cast<std::uint8_t>(std::clamp<std::int64_t>(u, 16, 240));
    result[1] = static_cast<std::uint8_t>(std::clamp<std::int64_t>(v, 16, 240));
}

struct Axis {
    std::vector<std::uint32_t> first;
    std::vector<std::uint32_t> second;
    std::vector<std::uint32_t> weight;
};

// Fixed-point centre sampling: identical sizes map each pixel to itself with zero weight.
Axis buildAxis(unsigned source, unsigned destination) {
    Axis axis;
    axis.first.resize(destination);
    axis.second.resize(destination);
    axis.weight.resize(destination);
    const auto limit = static_cast<std::uint64_t>(source - 1) * one;
    for (unsigned index = 0; index < destination; ++index) {
        // Destination sample centre in source fixed-point units, shifted by half a source pixel.
        const std::uint64_t numerator = (2ull * index + 1) * source * one;
        const std::uint64_t denominator = 2ull * destination;
        const std::uint64_t centre = numerator / denominator;
        std::uint64_t position = centre > one / 2 ? centre - one / 2 : 0;
        position = std::min(position, limit);
        const auto base = static_cast<std::uint32_t>(position / one);
        axis.first[index] = base;
        axis.second[index] = std::min(base + 1, source - 1);
        axis.weight[index] = static_cast<std::uint32_t>(position % one);
    }
    return axis;
}

struct Sample {
    std::uint32_t blue;
    std::uint32_t green;
    std::uint32_t red;
};

Sample samplePixel(const std::uint8_t* source, std::size_t stride, const Axis& x, const Axis& y, unsigned column, unsigned row) {
    const auto x0 = x.first[column];
    const auto x1 = x.second[column];
    const auto y0 = y.first[row];
    const auto y1 = y.second[row];
    const auto fx = x.weight[column];
    const auto fy = y.weight[row];
    const auto* top = source + static_cast<std::size_t>(y0) * stride;
    const auto* bottom = source + static_cast<std::size_t>(y1) * stride;
    Sample result{};
    std::uint32_t* channels[] = {&result.blue, &result.green, &result.red};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        const auto a = top + static_cast<std::size_t>(x0) * 4 + channel;
        const auto b = top + static_cast<std::size_t>(x1) * 4 + channel;
        const auto c = bottom + static_cast<std::size_t>(x0) * 4 + channel;
        const auto d = bottom + static_cast<std::size_t>(x1) * 4 + channel;
        const std::uint32_t horizontal0 = *a * (one - fx) + *b * fx;
        const std::uint32_t horizontal1 = *c * (one - fx) + *d * fx;
        *channels[channel] = (horizontal0 * (one - fy) + horizontal1 * fy + 32768) >> 16;
    }
    return result;
}

template<typename ReadPixel>
void convert(unsigned width, unsigned height, std::uint8_t* destination, ReadPixel read) {
    const auto lumaBytes = static_cast<std::size_t>(width) * height;
    for (unsigned row = 0; row < height; row += 2) {
        auto* y0 = destination + static_cast<std::size_t>(row) * width;
        auto* y1 = y0 + width;
        auto* uv = destination + lumaBytes + static_cast<std::size_t>(row / 2) * width;
        for (unsigned column = 0; column < width; column += 2) {
            const auto a = read(column, row);
            const auto b = read(column + 1, row);
            const auto c = read(column, row + 1);
            const auto d = read(column + 1, row + 1);
            y0[column] = luma(a.blue, a.green, a.red);
            y0[column + 1] = luma(b.blue, b.green, b.red);
            y1[column] = luma(c.blue, c.green, c.red);
            y1[column + 1] = luma(d.blue, d.green, d.red);
            chroma(a.blue + b.blue + c.blue + d.blue, a.green + b.green + c.green + d.green,
                a.red + b.red + c.red + d.red, uv + column);
        }
    }
}
} // namespace

void bgraToNv12(const std::uint8_t* source, std::size_t sourceBytes, std::size_t sourceStride,
        unsigned sourceWidth, unsigned sourceHeight, unsigned width, unsigned height,
        std::uint8_t* destination, std::size_t destinationBytes) {
    if (!source || !destination || sourceWidth == 0 || sourceHeight == 0 || width == 0 || height == 0
            || sourceWidth > maxDimension || sourceHeight > maxDimension || width > maxDimension || height > maxDimension
            || width % 2 || height % 2 || sourceStride < static_cast<std::size_t>(sourceWidth) * 4) {
        throw std::invalid_argument("Invalid BGRA/NV12 dimensions or stride");
    }
    const auto lumaBytes = static_cast<std::size_t>(width) * height;
    if (sourceStride > std::numeric_limits<std::size_t>::max() / sourceHeight
            || sourceBytes < sourceStride * sourceHeight || destinationBytes < lumaBytes + lumaBytes / 2) {
        throw std::invalid_argument("BGRA/NV12 buffer is too short");
    }
    if (sourceWidth == width && sourceHeight == height) {
        convert(width, height, destination, [=](unsigned column, unsigned row) {
            const auto* pixel = source + static_cast<std::size_t>(row) * sourceStride + column * 4;
            return Sample{pixel[0], pixel[1], pixel[2]};
        });
        return;
    }
    const auto x = buildAxis(sourceWidth, width);
    const auto y = buildAxis(sourceHeight, height);
    convert(width, height, destination, [&](unsigned column, unsigned row) {
        return samplePixel(source, sourceStride, x, y, column, row);
    });
}
} // namespace extdisplay
