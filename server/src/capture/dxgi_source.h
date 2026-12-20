#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace extdisplay {
// Phase 1 probe accepts only an explicitly named, attached secondary output.
class DxgiSource {
public:
    DxgiSource(std::wstring_view displayName, unsigned width, unsigned height);
    ~DxgiSource();
    DxgiSource(const DxgiSource&) = delete;
    DxgiSource& operator=(const DxgiSource&) = delete;

    // Copies the latest desktop image into the destination and reports whether the desktop had a
    // new frame. False means the destination still holds the previous content.
    bool writeNv12(std::uint8_t* destination, std::size_t bytes);
    unsigned capturedFrames() const;
    unsigned changedFrames() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace extdisplay
