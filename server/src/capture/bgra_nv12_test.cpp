#include "bgra_nv12.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool accepted, const char* failure) {
    if (!accepted) throw std::runtime_error(failure);
}

bool rejected(const std::vector<std::uint8_t>& source, std::size_t stride, unsigned sourceWidth, unsigned sourceHeight,
        unsigned width, unsigned height, std::vector<std::uint8_t>& destination) {
    try {
        extdisplay::bgraToNv12(source.data(), source.size(), stride, sourceWidth, sourceHeight, width, height,
            destination.data(), destination.size());
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

struct Colour {
    int blue, green, red;
};

Colour readNv12(const std::vector<std::uint8_t>& image, unsigned width, unsigned x, unsigned y) {
    const auto plane = static_cast<std::size_t>(width) * (image.size() * 2 / 3);
    const auto index = static_cast<std::size_t>(y) * width + x;
    return {image[plane + (index / 2) * 2], image[plane + (index / 2) * 2 + 1], image[index]};
}

// One chroma sample per 2x2 luma block: the caller supplies the block coordinates.
int chromaSample(const std::vector<std::uint8_t>& image, unsigned width, std::size_t plane, unsigned blockX, unsigned blockY) {
    return image[plane + static_cast<std::size_t>(blockY) * width + blockX * 2];
}
} // namespace

int main() {
    try {
        // Limited-range BT.709: pure white, pure black and a saturated colour.
        const std::vector<std::uint8_t> white(4 * 4 * 4, 255);
        const std::vector<std::uint8_t> black(4 * 4 * 4, 0);
        std::vector<std::uint8_t> image(4 * 4 * 3 / 2);
        extdisplay::bgraToNv12(white.data(), white.size(), 16, 4, 4, 4, 4, image.data(), image.size());
        check(image[0] == 235 && image[16] == 128 && image[17] == 128, "White not limited-range neutral");
        extdisplay::bgraToNv12(black.data(), black.size(), 16, 4, 4, 4, 4, image.data(), image.size());
        check(image[0] == 16 && image[16] == 128 && image[17] == 128, "Black not limited-range neutral");

        std::vector<std::uint8_t> red(4 * 4 * 4, 0);
        for (std::size_t pixel = 0; pixel < 16; ++pixel) { red[pixel * 4 + 2] = 255; }
        extdisplay::bgraToNv12(red.data(), red.size(), 16, 4, 4, 4, 4, image.data(), image.size());
        check(image[0] > 60 && image[0] < 70 && image[17] > 180, "Red not converted with BT.709 weights");

        // Scaling: a 2560x1600 source with 2x2 blocks reduces to 1280x720 preserving block identity.
        const unsigned sourceWidth = 2560, sourceHeight = 1600;
        std::vector<std::uint8_t> source(static_cast<std::size_t>(sourceWidth) * sourceHeight * 4);
        for (unsigned y = 0; y < sourceHeight; ++y) {
            for (unsigned x = 0; x < sourceWidth; ++x) {
                const bool bright = ((x / 320) + (y / 320)) % 2 == 0;
                auto* pixel = source.data() + (static_cast<std::size_t>(y) * sourceWidth + x) * 4;
                pixel[0] = pixel[1] = pixel[2] = bright ? 200 : 40;
                pixel[3] = 255;
            }
        }
        const unsigned width = 1280, height = 720;
        std::vector<std::uint8_t> scaled(static_cast<std::size_t>(width) * height * 3 / 2);
        extdisplay::bgraToNv12(source.data(), source.size(), static_cast<std::size_t>(sourceWidth) * 4,
            sourceWidth, sourceHeight, width, height, scaled.data(), scaled.size());
        const auto plane = static_cast<std::size_t>(width) * height;
        // Destination x=0 maps to source x=0 (bright block); x=200 maps to source x=400 (dark block).
        check(scaled[0] > 180 && scaled[0] < 200, "Scaled bright block not preserved");
        check(scaled[200] < 60 && scaled[200] > 16, "Scaled dark block not preserved");
        check(readNv12(scaled, width, 0, 0).red == scaled[0], "NV12 luma plane offset mismatch");
        check(scaled[0] > 16 && scaled[0] < 235, "Scaled luma outside legal range");
        check(chromaSample(scaled, width, plane, 320, 180) > 120 && chromaSample(scaled, width, plane, 320, 180) < 136,
            "Scaled grey chroma drifted from neutral");

        // Stride wider than the image must be honoured.
        std::vector<std::uint8_t> padded(32 * 4 * 4);
        for (unsigned y = 0; y < 4; ++y) {
            for (unsigned x = 0; x < 4; ++x) {
                auto* pixel = padded.data() + (static_cast<std::size_t>(y) * 32 + x) * 4;
                pixel[0] = pixel[1] = pixel[2] = 255; pixel[3] = 255;
            }
        }
        std::vector<std::uint8_t> fromPadded(4 * 4 * 3 / 2);
        extdisplay::bgraToNv12(padded.data(), padded.size(), 32, 4, 4, 4, 4, fromPadded.data(), fromPadded.size());
        check(fromPadded[0] == 235, "Padded stride not honoured");

        std::vector<std::uint8_t> tooSmall(4);
        check(rejected(white, 16, 4, 4, 4, 4, tooSmall), "Short destination accepted");
        check(rejected(white, 12, 4, 4, 4, 4, image), "Short stride accepted");
        check(rejected(white, 16, 4, 4, 3, 4, image), "Odd width accepted");
        check(rejected(white, 16, 4, 4, 4, 4, image) == false, "Identity conversion rejected");
        std::vector<std::uint8_t> smallSource(16);
        check(rejected(smallSource, 16, 4, 4, 4, 4, image), "Short source accepted");
        check(rejected({}, 16, 0, 4, 4, 4, image), "Zero source width accepted");
        std::cout << "PASS BGRA->NV12: limited range, BT.709, 2x downscale, padded stride, 5 invalid inputs\n";
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
